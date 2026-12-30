// CoopAuthority: o traço de um convidado refeito no documento oficial, do BEGIN ao commit. Separado de
// coop_authority.cpp (teto G5).

#include "coop_authority.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <algorithm>

namespace Draw::Coop {

namespace {

// Motor de um traço remoto (o original ou uma cópia da simetria), pronto para o primeiro ponto.
std::unique_ptr<BrushEngine> MakeStrokeEngine(const BrushParams& params, Color32 color, int32_t layer_id) {
    auto engine = std::make_unique<BrushEngine>();
    engine->SetParams(params);
    engine->SetActiveColor(color);
    engine->SetStabilizerLevel(static_cast<int>(params.stabilizer));
    engine->SetTargetLayerId(LayerOfPlane(layer_id));
    engine->SetPaintsMask(IsMaskPlane(layer_id));
    return engine;
}

// Mesma sequencia do replay deterministico: BeginStroke(p0), UpdateStroke(p1..), EndStroke.
void StepStroke(BrushEngine& engine, Canvas& canvas, const StrokePoint& point) {
    if (!engine.IsInStroke()) {
        engine.BeginStroke(canvas, point);
    } else {
        engine.UpdateStroke(canvas, point);
    }
}

} // namespace

std::optional<RejectedReason> CoopAuthority::BeginRemoteStroke(uint16_t peer, const StrokeBeginMsg& begin) {
    if (strokes_.count(peer) != 0) {
        return RejectedReason::Invalid;   // BEGIN sem END do traco anterior
    }
    if (!LayerEditable(begin.layer_id)) {
        return RejectedReason::NoSuchLayer;
    }
    if (!CanEdit(peer, begin.layer_id)) {
        return RejectedReason::NotAllowed;
    }
    RemoteStroke stroke;
    stroke.engine = MakeStrokeEngine(begin.params, begin.color, begin.layer_id);
    stroke.client_ref = begin.client_ref;
    stroke.layer_id = begin.layer_id;
    stroke.base = BaseNow();
    stroke.copies = begin.copies;
    for (const StrokeCopy& copy : stroke.copies.copies) {
        stroke.copy_engines.push_back(MakeStrokeEngine(copy.MapParams(begin.params), begin.color, begin.layer_id));
    }
    strokes_.emplace(peer, std::move(stroke));
    return std::nullopt;
}

void CoopAuthority::CollectDirty(RemoteStroke& stroke, const BrushEngine& engine,
                                 std::vector<std::pair<int32_t, int32_t>>& out) {
    for (const auto& tile : engine.LastDirtyTiles()) {
        stroke.touched.insert(tile);
        out.push_back(tile);   // repintar mesmo se ja tocado: o tile mudou neste lote
    }
    if (stroke.copy_engines.empty()) {
        return;   // traço comum: os retratos do motor único já são os de antes do traço
    }
    for (const auto& [key, old_tile] : engine.StrokeOldTiles()) {
        stroke.gesture_old_tiles.emplace(key, old_tile);   // não troca o que já está guardado
    }
}

std::vector<std::pair<int32_t, int32_t>> CoopAuthority::AddRemotePoints(uint16_t peer,
                                                                       const StrokePointsMsg& points,
                                                                       size_t first, size_t count) {
    std::vector<std::pair<int32_t, int32_t>> dirty;
    const auto it = strokes_.find(peer);
    if (it == strokes_.end() || it->second.client_ref != points.client_ref) {
        return dirty;
    }
    RemoteStroke& stroke = it->second;
    if (!FindPlaneLayer(canvas_, stroke.layer_id)) {
        return dirty;   // camada sumiu no meio do traco: o END fecha sem tiles
    }
    // Cada ponto vai ao original e depois a cada cópia, a ordem de quem pintou (F41f).
    for (size_t p = first; p < points.points.size() && p - first < count; ++p) {
        const StrokePoint& pt = points.points[p];
        StepStroke(*stroke.engine, canvas_, pt);
        CollectDirty(stroke, *stroke.engine, dirty);
        for (size_t i = 0; i < stroke.copy_engines.size(); ++i) {
            BrushEngine& copy_engine = *stroke.copy_engines[i];
            StepStroke(copy_engine, canvas_, stroke.copies.copies[i].MapPoint(pt, stroke.copies.center));
            CollectDirty(stroke, copy_engine, dirty);
        }
    }
    return dirty;
}

bool CoopAuthority::StepRemoteStrokeEnd(uint16_t peer, uint32_t client_ref,
                                        std::vector<std::pair<int32_t, int32_t>>& dirty) {
    const auto it = strokes_.find(peer);
    if (it == strokes_.end() || it->second.client_ref != client_ref ||
        !FindPlaneLayer(canvas_, it->second.layer_id)) {
        return false;
    }
    RemoteStroke& stroke = it->second;
    // Um motor só começa a fechar depois de o anterior fechar por inteiro: a ordem de quem pintou.
    const auto step = [&](BrushEngine& engine) {
        if (!engine.IsInStroke()) {
            return false;   // este já fechou numa fatia anterior
        }
        const bool stamped = engine.StepStrokePath(canvas_);
        if (!stamped) {
            engine.EndStroke(canvas_);
        }
        CollectDirty(stroke, engine, dirty);
        return stamped;
    };
    if (step(*stroke.engine)) {
        return true;
    }
    return std::any_of(stroke.copy_engines.begin(), stroke.copy_engines.end(),
                       [&step](const auto& engine) { return step(*engine); });
}

std::optional<CommitResult> CoopAuthority::EndRemoteStroke(uint16_t peer, uint32_t client_ref) {
    const auto it = strokes_.find(peer);
    if (it == strokes_.end() || it->second.client_ref != client_ref) {
        return std::nullopt;
    }
    RemoteStroke stroke = std::move(it->second);
    strokes_.erase(it);
    Layer* layer = FindPlaneLayer(canvas_, stroke.layer_id);
    const bool layer_alive = layer != nullptr;
    std::vector<std::pair<int32_t, int32_t>> last_dirty;   // o commit leva `touched`, não isto
    if (stroke.engine->IsInStroke() && layer_alive) {
        stroke.engine->EndStroke(canvas_);
    }
    CollectDirty(stroke, *stroke.engine, last_dirty);
    for (const auto& copy_engine : stroke.copy_engines) {
        if (copy_engine->IsInStroke() && layer_alive) {
            copy_engine->EndStroke(canvas_);
        }
        CollectDirty(stroke, *copy_engine, last_dirty);
    }
    const auto& old_tiles =
        stroke.copy_engines.empty() ? stroke.engine->StrokeOldTiles() : stroke.gesture_old_tiles;
    for (const auto& [key, old_tile] : old_tiles) {
        stroke.touched.insert({SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key)});
    }
    const std::vector<std::pair<int32_t, int32_t>> tiles(stroke.touched.begin(), stroke.touched.end());
    if (layer && !LayerEditable(stroke.layer_id)) {
        return DiscardMaskStroke(peer, client_ref, stroke.layer_id, *layer, tiles);
    }
    std::vector<TilePtr> previous = SharedPrevious(stroke.layer_id, tiles, old_tiles, stroke.base);
    std::vector<uint8_t> author_has;
    author_has.reserve(tiles.size());
    for (const auto& tile : tiles) {
        author_has.push_back(Undisturbed(stroke.layer_id, tile, stroke.base.seq) ? 1 : 0);
    }
    CommitResult result = MakeCommit(peer, client_ref, CommitKind::Stroke, stroke.layer_id, tiles);
    result.previous = std::move(previous);
    result.author_has = std::move(author_has);
    RecordUndo(result, old_tiles);
    return result;
}

} // namespace Draw::Coop
