#include "coop_authority.hpp"

#include "../core/tiles/sparse_grid.hpp"
#include "../core/base/ui_text_mark.hpp"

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

// Insere sem roubar a camada ativa de quem esta usando este Canvas (InsertLayer a troca).
void InsertKeepingActive(Canvas& canvas, size_t index, LayerPtr layer) {
    const Layer* active = canvas.ActiveLayer();
    const int active_id = active ? active->Id() : -1;
    canvas.InsertLayer(index, std::move(layer));
    const int restored = canvas.FindLayerIndexById(active_id);
    if (restored >= 0) {
        canvas.SetActiveLayerIndex(static_cast<size_t>(restored));
    }
}

} // namespace

CoopAuthority::CoopAuthority(Canvas& canvas, RoomMode mode) : canvas_(canvas), mode_(mode) {
    // Camadas existentes ao abrir a sala pertencem ao anfitriao (§6b).
    for (size_t i = 0; i < canvas_.LayerCount(); ++i) {
        if (const Layer* layer = canvas_.GetLayer(i)) {
            owners_[layer->Id()] = kHostId;
        }
    }
}

uint16_t CoopAuthority::OwnerOf(int32_t layer_id) const {
    const auto it = owners_.find(LayerOfPlane(layer_id));
    return (it == owners_.end()) ? kHostId : it->second;
}

bool CoopAuthority::CanEdit(uint16_t peer, int32_t layer_id) const {
    if (!FindPlaneLayer(canvas_, layer_id)) {
        return false;
    }
    if (peer == kHostId) {
        return true;   // o anfitriao edita qualquer camada, em qualquer modo
    }
    if (IsSpectator(peer)) {
        return false;
    }
    switch (mode_) {
        case RoomMode::Free:
            return true;
        case RoomMode::HostOnly:
            return false;
        case RoomMode::PerLayer:
            return OwnerOf(layer_id) == peer;
    }
    return false;
}

LayerOwnersMsg CoopAuthority::OwnersTable() const {
    LayerOwnersMsg table;
    for (size_t i = 0; i < canvas_.LayerCount(); ++i) {
        if (const Layer* layer = canvas_.GetLayer(i)) {
            table.owners.push_back({layer->Id(), OwnerOf(layer->Id())});
        }
    }
    return table;
}

bool CoopAuthority::Transfer(int32_t layer_id, uint16_t new_owner) {
    if (!canvas_.FindLayerById(layer_id)) {
        return false;
    }
    owners_[layer_id] = new_owner;
    return true;
}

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
                                                                       const StrokePointsMsg& points) {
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
    for (const StrokePoint& pt : points.points) {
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

bool CoopAuthority::HasRemoteStroke(uint16_t peer) const {
    return strokes_.count(peer) != 0;
}

int32_t CoopAuthority::RemoteStrokeLayer(uint16_t peer) const {
    const auto it = strokes_.find(peer);
    return (it == strokes_.end()) ? -1 : it->second.layer_id;
}

CommitResult CoopAuthority::CommitLocal(int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
                                          const std::unordered_map<uint64_t, TilePtr>* old_tiles,
                                          CommitKind kind, const StrokeBase* base,
                                          const MaskChange& mask) {
    std::vector<TilePtr> previous;
    if (old_tiles && base && kind == CommitKind::Stroke) {
        previous = SharedPrevious(layer_id, tiles, *old_tiles, *base);
    }
    CommitResult result = MakeCommit(kHostId, 0, kind, layer_id, tiles);
    result.header.mask_state = mask.after;
    result.previous = std::move(previous);
    if (old_tiles) {
        RecordUndo(result, *old_tiles, mask);
    }
    return result;
}

std::vector<TilePtr> CoopAuthority::SharedPrevious(
    int32_t layer_id, const std::vector<std::pair<int32_t, int32_t>>& tiles,
    const std::unordered_map<uint64_t, TilePtr>& old_tiles, const StrokeBase& base) const {
    std::vector<TilePtr> previous(tiles.size());
    if (base.document_epoch != document_epoch_) {
        return previous;   // alguém recebeu o documento com este traço pela metade
    }
    for (size_t i = 0; i < tiles.size(); ++i) {
        const auto [tx, ty] = tiles[i];
        const uint64_t key = SparseGrid::MakeKey(tx, ty);
        const auto old = old_tiles.find(key);
        if (old == old_tiles.end() || !old->second) {
            continue;
        }
        if (Undisturbed(layer_id, tiles[i], base.seq)) {
            previous[i] = old->second;
        }
    }
    return previous;
}

bool CoopAuthority::Undisturbed(int32_t layer_id, std::pair<int32_t, int32_t> tile, uint64_t base_seq) const {
    const auto last = last_commit_seq_.find({layer_id, tile.first, tile.second});
    if (last != last_commit_seq_.end() && last->second > base_seq) {
        return false;
    }
    const bool under_other_stroke = std::any_of(strokes_.begin(), strokes_.end(), [&](const auto& open) {
        return open.second.layer_id == layer_id && open.second.touched.count(tile) != 0;
    });
    const bool under_host_stroke = host_live_tiles_ && host_live_layer_ == layer_id &&
                                   host_live_tiles_->count(SparseGrid::MakeKey(tile.first, tile.second)) != 0;
    return !under_other_stroke && !under_host_stroke;
}

bool CoopAuthority::HasOpenStroke(int32_t layer_id) const {
    const bool host_painting = host_live_tiles_ && host_live_layer_ == layer_id && !host_live_tiles_->empty();
    return host_painting || std::any_of(strokes_.begin(), strokes_.end(), [layer_id](const auto& open) {
               return open.second.layer_id == layer_id;
           });
}

std::optional<LayerOpMsg> CoopAuthority::AddLayer(uint16_t peer, const LayerOpRequestMsg& request,
                                                  std::optional<RejectedReason>& rejection) {
    rejection.reset();
    if (request.op != LayerOpKind::Add) {
        rejection = RejectedReason::Invalid;
        return std::nullopt;
    }
    if (!CanCreate(peer)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    if (!HasRoomFor(peer, 1)) {
        rejection = RejectedReason::Invalid;
        return std::nullopt;
    }
    // Como a UI: acima da referencia e na mesma pasta; se a referencia e pasta, entra nela.
    size_t index = canvas_.LayerCount();
    int32_t parent = 0;
    const int above = canvas_.FindLayerIndexById(request.above_layer_id);
    if (above >= 0) {
        const Layer* ref = canvas_.GetLayer(static_cast<size_t>(above));
        const bool into_folder = ref->Type() == LayerType::Folder;
        index = static_cast<size_t>(above) + (into_folder ? 0 : 1);
        parent = into_folder ? ref->Id() : ref->ParentFolderId();
    }
    const std::string name = request.name.empty()
        ? (request.layer_type == LayerType::VectorLinework
               ? "Linework " + std::to_string(canvas_.LayerCount() + 1)
               : TranslateUiText("Draw::UiText", "Camada ") + std::to_string(canvas_.LayerCount() + 1))
        : request.name;
    auto layer = std::make_shared<Layer>(name, request.layer_type);
    const int id = canvas_.NextLayerId();
    layer->SetId(id);
    layer->SetParentFolderId(parent);
    InsertKeepingActive(canvas_, index, layer);
    owners_[id] = peer;

    LayerOpMsg op;
    op.seq = next_seq_++;
    op.author = peer;
    op.client_ref = request.client_ref;
    op.op = LayerOpKind::Add;
    op.layer_id = id;
    op.name = name;
    op.above_layer_id = (above >= 0) ? request.above_layer_id : -1;
    op.layer_type = request.layer_type;
    return op;
}

CoopAuthority::PeerLeftResult CoopAuthority::PeerLeft(uint16_t peer) {
    PeerLeftResult result;
    const auto it = strokes_.find(peer);
    if (it != strokes_.end()) {
        result.flushed = EndRemoteStroke(peer, it->second.client_ref);
    }
    for (auto& [layer_id, owner] : owners_) {
        if (owner == peer && canvas_.FindLayerById(layer_id)) {
            owner = kHostId;   // camadas de quem saiu passam ao anfitriao (§6b)
            result.transferred_layers.push_back(layer_id);
        }
    }
    return result;
}

uint32_t CoopAuthority::TileVersion(int32_t layer_id, int32_t tx, int32_t ty) const {
    const auto it = versions_.find({layer_id, tx, ty});
    return (it == versions_.end()) ? 0 : it->second;
}

std::vector<TileVersionEntry> CoopAuthority::VersionsTable() const {
    std::vector<TileVersionEntry> table;
    table.reserve(versions_.size());
    for (const auto& [key, version] : versions_) {
        const auto& [layer_id, tx, ty] = key;
        table.push_back({layer_id, tx, ty, version});
    }
    return table;
}

CommitResult CoopAuthority::MakeCommit(uint16_t author, uint32_t client_ref, CommitKind kind,
                                       int32_t layer_id,
                                       const std::vector<std::pair<int32_t, int32_t>>& tiles) {
    CommitResult result;
    result.header.seq = next_seq_++;
    result.header.author = author;
    result.header.client_ref = client_ref;
    result.header.kind = kind;
    result.header.layer_id = layer_id;
    result.header.tile_count = static_cast<uint32_t>(tiles.size());
    result.header.wet_clock = canvas_.WetClock();   // EndStroke já avançou o relógio (F21h)
    result.tiles = tiles;
    for (const auto& [tx, ty] : tiles) {
        result.versions.push_back(++versions_[{layer_id, tx, ty}]);
        last_commit_seq_[{layer_id, tx, ty}] = result.header.seq;
        AuthorRun& run = author_runs_[{layer_id, tx, ty}];
        if (run.author != author || run.first_version == 0) {
            run = {author, result.versions.back()};
        }
    }
    // Um commit NOVO nos mesmos tiles invalida os redos pendentes (regra classica de redo).
    // UNDO e REDO nao invalidam: desfazer varias vezes empilha varios redos.
    const bool invalidates_redo = kind != CommitKind::Undo && kind != CommitKind::Redo;
    if (invalidates_redo && !redo_history_.empty()) {
        const auto touches = [&](const RedoRecord& r) {
            if (r.layer_id != layer_id) {
                return false;
            }
            for (const RedoTile& t : r.tiles) {
                for (const auto& [tx, ty] : tiles) {
                    if (t.tx == tx && t.ty == ty) {
                        return true;
                    }
                }
            }
            return false;
        };
        redo_history_.erase(std::remove_if(redo_history_.begin(), redo_history_.end(), touches),
                            redo_history_.end());
    }
    return result;
}

} // namespace Draw::Coop
