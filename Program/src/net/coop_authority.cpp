#include "coop_authority.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <algorithm>

namespace Draw::Coop {

namespace {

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
    const auto it = owners_.find(layer_id);
    return (it == owners_.end()) ? kHostId : it->second;
}

bool CoopAuthority::CanEdit(uint16_t peer, int32_t layer_id) const {
    if (!canvas_.FindLayerById(layer_id)) {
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

bool CoopAuthority::LayerEditable(int32_t layer_id) const {
    const Layer* layer = canvas_.FindLayerById(layer_id);
    return layer && layer->Type() == LayerType::Raster && !layer->IsLinework();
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
    stroke.engine = std::make_unique<BrushEngine>();
    stroke.engine->SetParams(begin.params);
    stroke.engine->SetActiveColor(begin.color);
    stroke.engine->SetStabilizerLevel(static_cast<int>(begin.params.stabilizer));
    stroke.engine->SetTargetLayerId(begin.layer_id);
    stroke.client_ref = begin.client_ref;
    stroke.layer_id = begin.layer_id;
    strokes_.emplace(peer, std::move(stroke));
    return std::nullopt;
}

void CoopAuthority::CollectDirty(RemoteStroke& stroke, std::vector<std::pair<int32_t, int32_t>>& out) {
    for (const auto& tile : stroke.engine->LastDirtyTiles()) {
        stroke.touched.insert(tile);
        out.push_back(tile);   // repintar mesmo se ja tocado: o tile mudou neste lote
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
    if (!canvas_.FindLayerById(stroke.layer_id)) {
        return dirty;   // camada sumiu no meio do traco: o END fecha sem tiles
    }
    // Mesma sequencia do replay deterministico: BeginStroke(p0), UpdateStroke(p1..), EndStroke.
    for (const StrokePoint& pt : points.points) {
        if (!stroke.engine->IsInStroke()) {
            stroke.engine->BeginStroke(canvas_, pt);
        } else {
            stroke.engine->UpdateStroke(canvas_, pt);
        }
        CollectDirty(stroke, dirty);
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
    if (stroke.engine->IsInStroke() && canvas_.FindLayerById(stroke.layer_id)) {
        stroke.engine->EndStroke(canvas_);
    }
    for (const auto& [key, old_tile] : stroke.engine->StrokeOldTiles()) {
        stroke.touched.insert({SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key)});
    }
    const std::vector<std::pair<int32_t, int32_t>> tiles(stroke.touched.begin(), stroke.touched.end());
    CommitResult result = MakeCommit(peer, client_ref, CommitKind::Stroke, stroke.layer_id, tiles);
    RecordUndo(result, stroke.engine->StrokeOldTiles());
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
                                          CommitKind kind) {
    CommitResult result = MakeCommit(kHostId, 0, kind, layer_id, tiles);
    if (old_tiles) {
        RecordUndo(result, *old_tiles);
    }
    return result;
}

std::optional<LayerOpMsg> CoopAuthority::AddLayer(uint16_t peer, const LayerOpRequestMsg& request,
                                                  std::optional<RejectedReason>& rejection) {
    rejection.reset();
    if (request.op != LayerOpKind::Add) {
        rejection = RejectedReason::Invalid;
        return std::nullopt;
    }
    if (peer != kHostId && mode_ == RoomMode::HostOnly) {
        rejection = RejectedReason::NotAllowed;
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
               : "Camada " + std::to_string(canvas_.LayerCount() + 1))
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
