#include "liquify_session.hpp"
#include "../layers/layer_tree.hpp"
#include <algorithm>
#include <cstring>
#include <utility>

namespace Draw {

namespace {

[[nodiscard]] RectI TileRect(uint64_t key) noexcept {
    const int32_t x0 = SparseGrid::KeyToTileX(key) * Tile::SIZE;
    const int32_t y0 = SparseGrid::KeyToTileY(key) * Tile::SIZE;
    return RectI(x0, y0, x0 + Tile::SIZE, y0 + Tile::SIZE);
}

// O ladrilho volta a ser o do original (ou some, se o original não tinha ladrilho ali).
void RestoreTile(const SparseGrid& original, SparseGrid& live, uint64_t key) {
    const int32_t tx = SparseGrid::KeyToTileX(key);
    const int32_t ty = SparseGrid::KeyToTileY(key);
    const Tile* source = original.GetTile(tx, ty);
    if (!source) {
        live.RemoveTile(tx, ty);
        return;
    }
    if (Tile* dest = live.GetOrCreateTile(tx, ty)) {
        *dest = *source;
        dest->MarkDirty();
    }
}

// Os ladrilhos juntados em faixas horizontais sem buraco: cada faixa é um lote só, que o redesenho
// reparte entre threads.
[[nodiscard]] std::vector<RectI> TileRuns(const std::unordered_set<uint64_t>& tiles) {
    std::vector<RectI> rects;
    rects.reserve(tiles.size());
    for (const uint64_t key : tiles) {
        rects.push_back(TileRect(key));
    }
    std::sort(rects.begin(), rects.end(), [](const RectI& a, const RectI& b) {
        return a.y0 != b.y0 ? a.y0 < b.y0 : a.x0 < b.x0;
    });
    std::vector<RectI> runs;
    for (const RectI& rect : rects) {
        if (!runs.empty() && runs.back().y0 == rect.y0 && runs.back().x1 == rect.x0) {
            runs.back().x1 = rect.x1;
        } else {
            runs.push_back(rect);
        }
    }
    return runs;
}

} // namespace

bool LiquifySession::Accepts(const Canvas& canvas, const Layer* layer) noexcept {
    return layer && layer->Type() == LayerType::Raster && !IsLayerLocked(canvas, *layer);
}

bool LiquifySession::Begin(const Canvas& canvas, const std::vector<int>& layer_ids, bool with_wet) {
    Close();
    for (const int id : layer_ids) {
        const Layer* layer = canvas.FindLayerById(id);
        if (!Accepts(canvas, layer)) {
            continue;
        }
        Target target;
        target.layer_id = id;
        target.lock_alpha = layer->IsLockTransparency();
        target.has_mask = layer->HasMask();
        target.color = layer->Grid().ShareTiles();
        if (target.has_mask) {
            target.mask = layer->MaskGrid().ShareTiles();
        }
        if (with_wet) {
            target.wet = layer->WetGrid().ShareTiles();
        }
        targets_.push_back(std::move(target));
    }
    if (targets_.empty()) {
        return false;
    }
    clip_ = RectI(0, 0, canvas.Width(), canvas.Height());
    selection_ = canvas.GetSelection().SharedSnapshot();
    return true;
}

std::vector<int> LiquifySession::LayerIds() const {
    std::vector<int> ids;
    ids.reserve(targets_.size());
    for (const Target& target : targets_) {
        ids.push_back(target.layer_id);
    }
    return ids;
}

bool LiquifySession::HasPlane(const Target& target, Plane plane) noexcept {
    switch (plane) {
        case Plane::Color:
            return true;
        case Plane::Mask:
            return target.has_mask;
        case Plane::Wet:
            return target.wet.ActiveTileCount() > 0;
    }
    return false;
}

const SparseGrid& LiquifySession::OriginalOf(const Target& target, Plane plane) noexcept {
    switch (plane) {
        case Plane::Mask:
            return target.mask;
        case Plane::Wet:
            return target.wet;
        case Plane::Color:
            break;
    }
    return target.color;
}

SparseGrid& LiquifySession::LiveOf(Layer& layer, Plane plane) noexcept {
    switch (plane) {
        case Plane::Mask:
            return layer.MaskGrid();
        case Plane::Wet:
            return layer.WetGrid();
        case Plane::Color:
            break;
    }
    return layer.Grid();
}

LiquifyWarpOptions LiquifySession::OptionsFor(const Target& target, Plane plane) const noexcept {
    LiquifyWarpOptions options;
    options.clip = clip_;
    options.selection = selection_.HasSelection() ? &selection_ : nullptr;
    // A umidade guarda um relógio nos canais de cor: anda junto, mas sem misturar células.
    options.sampling = (plane == Plane::Wet) ? LiquifySampling::Nearest : LiquifySampling::Bilinear;
    options.lock_alpha = (plane == Plane::Color) && target.lock_alpha;
    return options;
}

void LiquifySession::DrawArea(Canvas& canvas, const RectI& area) const {
    // Todas as camadas e planos num lote só: os ladrilhos são repartidos entre threads.
    std::vector<LiquifyWarpPass> passes;
    for (const Target& target : targets_) {
        Layer* layer = canvas.FindLayerById(target.layer_id);
        if (!layer) {
            continue;
        }
        for (const Plane plane : {Plane::Color, Plane::Mask, Plane::Wet}) {
            if (HasPlane(target, plane)) {
                passes.push_back(LiquifyWarpPass{&OriginalOf(target, plane), &LiveOf(*layer, plane),
                                                 OptionsFor(target, plane)});
            }
        }
        layer->BumpRevision();
    }
    WarpLiquifyAreas(field_, area, passes);
}

void LiquifySession::MarkTiles(const RectI& area) {
    const int32_t tx0 = area.x0 >> Tile::COORD_SHIFT;
    const int32_t ty0 = area.y0 >> Tile::COORD_SHIFT;
    const int32_t tx1 = (area.x1 - 1) >> Tile::COORD_SHIFT;
    const int32_t ty1 = (area.y1 - 1) >> Tile::COORD_SHIFT;
    for (int32_t ty = ty0; ty <= ty1; ++ty) {
        for (int32_t tx = tx0; tx <= tx1; ++tx) {
            const uint64_t key = SparseGrid::MakeKey(tx, ty);
            touched_.insert(key);
            if (!gestures_.empty()) {
                gestures_.back().tiles.insert(key);
            }
        }
    }
}

RectI LiquifySession::RedrawArea(Canvas& canvas, const RectI& area) {
    const RectI bounded = area.Intersected(clip_);
    if (bounded.IsEmpty()) {
        return RectI();
    }
    MarkTiles(bounded);
    DrawArea(canvas, bounded);
    return bounded;
}

RectI LiquifySession::RedrawTiles(Canvas& canvas, const std::unordered_set<uint64_t>& tiles) const {
    RectI dirty;
    for (const RectI& run : TileRuns(tiles)) {
        const RectI bounded = run.Intersected(clip_);
        if (bounded.IsEmpty()) {
            continue;
        }
        DrawArea(canvas, bounded);
        dirty = LiquifyUnite(dirty, bounded);
    }
    return dirty;
}

void LiquifySession::PushGesture() {
    if (gestures_.size() >= kLiquifyGestureUndoLimit) {
        gestures_.erase(gestures_.begin());   // o gesto mais antigo deixa de ser desfeito sozinho
    }
    gestures_.push_back(Gesture{field_, {}});
}

void LiquifySession::EndMotion() noexcept {
    in_gesture_ = false;
    coast_ = Coast();
    adjusting_ = false;
    adjust_amount_ = 1;
}

void LiquifySession::FollowTrail(const LiquifyBrush& brush, Vec2 delta) noexcept {
    // Uma linha não tem sentido: voltar por ela reforça a mesma direção em vez de anulá-la.
    const bool backwards = trail_.x * delta.x + trail_.y * delta.y < 0;
    trail_ = backwards ? trail_ - delta : trail_ + delta;
    const double length = trail_.Length();
    const double limit = brush.Radius() * kLiquifyEdgeTrail;
    if (length > limit) {
        trail_ = trail_ * (limit / length);
    }
}

RectI LiquifySession::Press(Canvas& canvas, const LiquifyBrush& brush, Vec2 pos, double pressure) {
    if (!IsActive()) {
        return RectI();
    }
    EndMotion();
    PushGesture();
    in_gesture_ = true;
    trail_ = Vec2();
    last_pos_ = pos;
    return RedrawArea(canvas, StampLiquify(field_, brush, pos, Vec2(), pressure));
}

RectI LiquifySession::Move(Canvas& canvas, const LiquifyBrush& brush, Vec2 pos, double pressure) {
    if (!in_gesture_ || IsCoasting()) {
        return RectI();
    }
    FollowTrail(brush, pos - last_pos_);
    const RectI changed = StampLiquifySegment(field_, brush, last_pos_, pos, pressure, trail_);
    last_pos_ = pos;
    return RedrawArea(canvas, changed);
}

RectI LiquifySession::Dwell(Canvas& canvas, const LiquifyBrush& brush, double pressure) {
    if (!in_gesture_ || IsCoasting()) {
        return RectI();
    }
    return RedrawArea(canvas, StampLiquify(field_, brush, last_pos_, DirectionFor(brush), pressure));
}

void LiquifySession::Release() noexcept {
    if (!in_gesture_) {
        return;
    }
    EndMotion();
    // Gesto que não redesenhou nada (clique sem arrastar, no Empurrar) não conta para o desfazer.
    if (!gestures_.empty() && gestures_.back().tiles.empty()) {
        gestures_.pop_back();
    }
}

bool LiquifySession::UndoGesture(Canvas& canvas, RectI& out_dirty) {
    out_dirty = RectI();
    if (gestures_.empty()) {
        return false;
    }
    Gesture gesture = std::move(gestures_.back());
    gestures_.pop_back();
    EndMotion();
    field_ = std::move(gesture.field_before);
    out_dirty = RedrawTiles(canvas, gesture.tiles);
    return true;
}

RectI LiquifySession::RestoreAll(Canvas& canvas) {
    field_.Clear();
    gestures_.clear();
    EndMotion();
    return RedrawTiles(canvas, touched_);
}

// O ladrilho da camada ainda mostra a prévia da sessão? Se não, alguém escreveu nele: o que está
// lá vira o original. true = o original mudou.
bool LiquifySession::RebaseTile(Target& target, Plane plane, const Layer& layer, int32_t tx, int32_t ty) const {
    SparseGrid& original = plane == Plane::Mask ? target.mask : target.color;
    const Tile* current = (plane == Plane::Mask ? layer.MaskGrid() : layer.Grid()).GetTile(tx, ty);
    Tile expected;
    const bool has_pixels =
        WarpLiquifyTile(original, field_, tx, ty, OptionsFor(target, plane), expected);
    const bool still_preview = current
        ? std::memcmp(current->Data(), expected.Data(), Tile::BYTE_SIZE) == 0
        : !has_pixels;
    if (still_preview) {
        return false;
    }
    if (!current) {
        original.RemoveTile(tx, ty);
    } else if (Tile* base = original.GetOrCreateTile(tx, ty)) {
        *base = *current;
    }
    return true;
}

RectI LiquifySession::Rebase(Canvas& canvas, int layer_id,
                             const std::vector<std::pair<int32_t, int32_t>>& tiles) {
    bool rebased = false;
    for (Target& target : targets_) {
        if (layer_id >= 0 && target.layer_id != layer_id) {
            continue;
        }
        const Layer* layer = canvas.FindLayerById(target.layer_id);
        if (!layer) {
            continue;
        }
        for (const auto& [tx, ty] : tiles) {
            for (const Plane plane : {Plane::Color, Plane::Mask}) {
                rebased = (HasPlane(target, plane) && RebaseTile(target, plane, *layer, tx, ty)) || rebased;
            }
        }
    }
    // Pixels deslocados podem vir dos ladrilhos trocados: toda a prévia é refeita.
    return rebased ? RedrawTiles(canvas, touched_) : RectI();
}

bool LiquifySession::Apply(Canvas& canvas, HistoryManager& history, std::vector<LiquifyLayerChange>* changes) {
    return IsActive() && PushParts(history, BuildParts(&canvas), changes);
}

bool LiquifySession::ApplyDetached(HistoryManager& history, std::vector<LiquifyLayerChange>* changes) {
    return IsActive() && PushParts(history, BuildParts(nullptr), changes);
}

RectI LiquifySession::Cancel(Canvas& canvas) {
    RectI dirty;
    for (const Target& target : targets_) {
        Layer* layer = canvas.FindLayerById(target.layer_id);
        if (!layer) {
            continue;
        }
        for (const uint64_t key : touched_) {
            for (const Plane plane : {Plane::Color, Plane::Mask, Plane::Wet}) {
                if (HasPlane(target, plane)) {
                    RestoreTile(OriginalOf(target, plane), LiveOf(*layer, plane), key);
                }
            }
        }
        layer->BumpRevision();
    }
    for (const uint64_t key : touched_) {
        dirty = LiquifyUnite(dirty, TileRect(key));
    }
    Close();
    return dirty;
}

size_t LiquifySession::FieldMemoryBytes() const noexcept {
    size_t bytes = field_.MemoryBytes();
    for (const Gesture& gesture : gestures_) {
        bytes += gesture.field_before.MemoryBytes();
    }
    return bytes;
}

void LiquifySession::Close() noexcept {
    targets_.clear();
    selection_ = Selection();
    clip_ = RectI();
    field_.Clear();
    touched_.clear();
    gestures_.clear();
    EndMotion();
}

} // namespace Draw
