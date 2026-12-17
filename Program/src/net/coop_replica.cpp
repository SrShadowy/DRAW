#include "coop_replica.hpp"
#include "coop_authority.hpp"
#include "coop_tiles.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <algorithm>

namespace Draw::Coop {

namespace {

// Folga para tiles parcialmente fora da borda do canvas.
constexpr int32_t kTileMarginTiles = 1;

int32_t TilesSpanning(int32_t pixels) noexcept {
    return (pixels + Tile::SIZE - 1) / Tile::SIZE;
}

} // namespace

CoopReplica::CoopReplica(Canvas& canvas, uint16_t my_peer_id, uint64_t base_seq)
    : canvas_(canvas), my_id_(my_peer_id), last_seq_(base_seq) {}

void CoopReplica::SetOwners(const LayerOwnersMsg& table) {
    owners_.clear();
    for (const LayerOwnerMsg& o : table.owners) {
        owners_[o.layer_id] = o.owner;
    }
}

void CoopReplica::SetOwner(const LayerOwnerMsg& owner) {
    owners_[owner.layer_id] = owner.owner;
}

uint16_t CoopReplica::OwnerOf(int32_t layer_id) const {
    const auto it = owners_.find(layer_id);
    return (it == owners_.end()) ? kHostId : it->second;
}

bool CoopReplica::CanEdit(int32_t layer_id) const {
    if (!canvas_.FindLayerById(layer_id)) {
        return false;
    }
    if (my_id_ == kHostId) {
        return true;
    }
    if (spectator_) {
        return false;
    }
    switch (mode_) {
        case RoomMode::Free:
            return true;
        case RoomMode::HostOnly:
            return false;
        case RoomMode::PerLayer:
            return OwnerOf(layer_id) == my_id_;
    }
    return false;
}

size_t CoopReplica::MaxTilesPerCommit() const noexcept {
    const int32_t cols = TilesSpanning(canvas_.Width()) + kTileMarginTiles;
    const int32_t rows = TilesSpanning(canvas_.Height()) + kTileMarginTiles;
    return static_cast<size_t>(cols) * static_cast<size_t>(rows);
}

bool CoopReplica::TileInCanvas(int32_t tx, int32_t ty) const noexcept {
    return tx >= -kTileMarginTiles && ty >= -kTileMarginTiles &&
           tx <= TilesSpanning(canvas_.Width()) && ty <= TilesSpanning(canvas_.Height());
}

bool CoopReplica::BeginCommit(const CommitMsg& commit, std::optional<AppliedCommit>& applied) {
    applied.reset();
    if (pending_commit_ || commit.seq <= last_seq_ || commit.tile_count > MaxTilesPerCommit()) {
        return false;
    }
    PendingCommit pending;
    pending.header = commit;
    pending_commit_ = std::move(pending);
    if (commit.tile_count == 0) {
        applied = Apply(*pending_commit_);
        pending_commit_.reset();
    }
    return true;
}

// Empty = nullptr; outro = ladrilho decodificado. false = dado inválido.
bool CoopReplica::DecodeCommitPayload(TileEncoding encoding, const Bytes& data, TilePtr& out) {
    out.reset();
    if (encoding == TileEncoding::Empty) {
        return data.empty();
    }
    out = std::make_shared<Tile>();
    return DecodeTilePayload(encoding, data, *out);
}

bool CoopReplica::AddCommitTile(const CommitTileMsg& tile, std::optional<AppliedCommit>& applied) {
    applied.reset();
    if (!pending_commit_ || tile.seq != pending_commit_->header.seq || !TileInCanvas(tile.tx, tile.ty)) {
        return false;
    }
    TilePtr decoded;
    TilePtr wet;
    // A diferença é descomprimida como um ladrilho comum; vira conteúdo em Apply, com a base.
    // Confirmação e ladrilho ultrapassado não trazem pixels.
    const bool has_pixels = tile.encoding == TileEncoding::Zlib || tile.encoding == TileEncoding::ZlibXor;
    if (!DecodeCommitPayload(has_pixels ? TileEncoding::Zlib : TileEncoding::Empty, tile.data, decoded) ||
        !DecodeCommitPayload(tile.wet_encoding, tile.wet_data, wet)) {
        return false;   // decodificado num tile temporario: nada foi aplicado
    }
    pending_commit_->coords.emplace_back(tile.tx, tile.ty);
    pending_commit_->tiles.push_back(std::move(decoded));
    pending_commit_->wet_tiles.push_back(std::move(wet));
    pending_commit_->versions.push_back(tile.version);
    pending_commit_->encodings.push_back(tile.encoding);
    pending_commit_->content_crcs.push_back(tile.content_crc);
    if (pending_commit_->tiles.size() == pending_commit_->header.tile_count) {
        applied = Apply(*pending_commit_);
        pending_commit_.reset();
    }
    return true;
}

bool CoopReplica::PendingStroke::Touches(uint64_t key) const {
    return old_tiles.count(key) != 0 || (live_old_tiles && live_old_tiles->count(key) != 0);
}

const Tile* CoopReplica::OfficialBase(const PendingStroke* confirmed, const Layer& layer,
                                      uint64_t key) const {
    // A base de um traço pendente: a que um commit anterior deixou (rebase), senão o retrato de
    // antes do traço. nullptr = este traço não cobre o ladrilho.
    const auto base_of = [&](const PendingStroke& stroke) -> const TilePtr* {
        if (stroke.layer_id != layer.Id()) {
            return nullptr;
        }
        const auto kept = stroke.old_tiles.find(key);
        if (kept != stroke.old_tiles.end()) {
            return &kept->second;
        }
        if (stroke.live_old_tiles) {
            const auto live = stroke.live_old_tiles->find(key);
            return live != stroke.live_old_tiles->end() ? &live->second : nullptr;
        }
        return nullptr;
    };
    if (confirmed) {
        if (const TilePtr* base = base_of(*confirmed)) {
            return base->get();
        }
    }
    for (const auto& [ref, stroke] : pending_strokes_) {   // do mais antigo ao mais novo
        if (const TilePtr* base = base_of(stroke)) {
            return base->get();
        }
    }
    return layer.Grid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
}

bool CoopReplica::RebaseIfPreviewed(int32_t layer_id, uint64_t key, const TilePtr& official) {
    bool previewed = false;
    for (auto& [ref, stroke] : pending_strokes_) {
        if (stroke.layer_id == layer_id && stroke.Touches(key)) {
            stroke.old_tiles[key] = official;
            previewed = true;
        }
    }
    return previewed;
}

void CoopReplica::WriteTile(SparseGrid& grid, int32_t tx, int32_t ty, const TilePtr& tile) {
    if (!tile) {
        grid.RemoveTile(tx, ty);
        return;
    }
    Tile* target = grid.GetOrCreateTile(tx, ty);
    std::copy(tile->Data(), tile->Data() + Tile::PIXEL_COUNT, target->Data());
    target->MarkDirty(true);
}

// Tiles que a previa pintou e o Host NAO (previa divergente): voltam a base oficial. Sem isto a
// sobra da previa ficaria para sempre so neste convidado.
void CoopReplica::UndoLeftovers(const PendingStroke& confirmed, const PendingCommit& commit,
                                std::vector<std::pair<int32_t, int32_t>>& repaint) {
    Layer* layer = canvas_.FindLayerById(confirmed.layer_id);
    if (!layer) {
        return;
    }
    for (const auto& [key, base] : confirmed.old_tiles) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        const bool in_commit = commit.header.layer_id == confirmed.layer_id &&
            std::find(commit.coords.begin(), commit.coords.end(), std::make_pair(tx, ty)) != commit.coords.end();
        if (in_commit || RebaseIfPreviewed(confirmed.layer_id, key, base)) {
            continue;
        }
        WriteTile(layer->Grid(), tx, ty, base);
        repaint.emplace_back(tx, ty);
    }
    layer->BumpRevision();
}

bool CoopReplica::ResolveTile(PendingCommit& commit, size_t i, const PendingStroke* confirmed,
                              const Layer& layer) const {
    const uint64_t key = SparseGrid::MakeKey(commit.coords[i].first, commit.coords[i].second);
    if (commit.encodings[i] == TileEncoding::ZlibXor) {
        ApplyTileDiff(*commit.tiles[i], OfficialBase(confirmed, layer, key));
        return TileCrc32(*commit.tiles[i]) == commit.content_crcs[i];
    }
    if (commit.encodings[i] != TileEncoding::Same) {
        return true;
    }
    if (!confirmed) {
        return false;
    }
    const auto sent = confirmed->submitted.find(key);
    if (sent == confirmed->submitted.end() || !sent->second) {
        return false;
    }
    commit.tiles[i] = sent->second;
    return TileCrc32(*sent->second) == commit.content_crcs[i];
}

AppliedCommit CoopReplica::Apply(PendingCommit& commit) {
    AppliedCommit result;
    result.header = commit.header;
    canvas_.SetWetClock(commit.header.wet_clock);
    result.tiles = commit.coords;
    last_seq_ = commit.header.seq;
    std::optional<PendingStroke> confirmed;
    if (commit.header.author == my_id_) {
        // O Host confirmou meu traco. Os que restam sao MAIS NOVOS: o commit e a base deles.
        const auto it = pending_strokes_.find(commit.header.client_ref);
        if (it != pending_strokes_.end()) {
            confirmed = std::move(it->second);
            pending_strokes_.erase(it);
        }
    }
    Layer* layer = canvas_.FindLayerById(commit.header.layer_id);
    if (layer) {
        SparseGrid& grid = layer->Grid();
        for (size_t i = 0; i < commit.coords.size(); ++i) {
            const auto [tx, ty] = commit.coords[i];
            const uint64_t key = SparseGrid::MakeKey(tx, ty);
            if (commit.encodings[i] == TileEncoding::Superseded) {
                continue;   // um commit que já vem vindo traz este ladrilho inteiro
            }
            if (!ResolveTile(commit, i, confirmed ? &*confirmed : nullptr, *layer)) {
                // A base daqui não era a do Host. O ladrilho e a versão ficam como estavam (um delta
                // meu em cima dele é recusado por versão) até ele chegar de novo.
                result.missing.emplace_back(tx, ty);
                continue;
            }
            if (i < commit.versions.size()) {
                tile_versions_[{commit.header.layer_id, tx, ty}] = commit.versions[i];
            }
            // Confirmação: o conteúdo oficial saiu daqui. O que houver a mais no ladrilho é trabalho
            // novo por cima dele (outro traço, a prévia de uma ferramenta) e fica.
            const bool already_here = commit.encodings[i] == TileEncoding::Same;
            if (!RebaseIfPreviewed(commit.header.layer_id, key, commit.tiles[i]) && !already_here) {
                WriteTile(grid, tx, ty, commit.tiles[i]);
            }
            // A umidade não tem prévia: a do Host vale sempre (só muda a pega dos próximos traços).
            if (i < commit.wet_tiles.size()) {
                WriteTile(layer->WetGrid(), tx, ty, commit.wet_tiles[i]);
            }
        }
        layer->BumpRevision();
        canvas_.SetModified(true);
    }
    if (commit.header.author == my_id_ && !commit.coords.empty()) {
        const CommitKind kind = commit.header.kind;
        // Um REDO tambem vira desfazivel; o UNDO do meu proprio commit vira refazivel.
        // Edição de Linework chega como commit de traço, mas o Host não guarda como desfazê-la:
        // fica fora da fila, senão o próximo Ctrl+Z seria gasto num pedido que ele recusa.
        const bool host_can_undo = !(layer && layer->IsLinework());
        if (host_can_undo &&
            (kind == CommitKind::Stroke || kind == CommitKind::Delta || kind == CommitKind::Redo)) {
            own_undo_.Add(commit.header.client_ref, commit.header.seq);
        }
        if (kind == CommitKind::Undo) {
            own_redo_.Add(commit.header.client_ref, commit.header.seq);
        }
    }
    if (confirmed) {
        UndoLeftovers(*confirmed, commit, result.tiles);
    }
    return result;
}

bool CoopReplica::ApplyLayerOp(const LayerOpMsg& op) {
    if (op.op != LayerOpKind::Add || op.seq <= last_seq_ || canvas_.FindLayerById(op.layer_id)) {
        return false;
    }
    last_seq_ = op.seq;
    size_t index = canvas_.LayerCount();
    const int above = canvas_.FindLayerIndexById(op.above_layer_id);
    if (above >= 0) {
        index = static_cast<size_t>(above) + 1;
    }
    const Layer* active = canvas_.ActiveLayer();
    const int active_id = active ? active->Id() : -1;
    auto layer = std::make_shared<Layer>(op.name, op.layer_type);
    layer->SetId(op.layer_id);
    canvas_.EnsureNextLayerIdGreaterThan(op.layer_id);
    canvas_.InsertLayer(index, layer);
    owners_[op.layer_id] = op.author;
    if (op.author != my_id_) {
        const int restored = canvas_.FindLayerIndexById(active_id);
        if (restored >= 0) {
            canvas_.SetActiveLayerIndex(static_cast<size_t>(restored));
        }
    }
    canvas_.SetModified(true);
    return true;
}

bool CoopReplica::ApplyLayerTree(const LayerTreeMsg& tree) {
    if (pending_commit_ || tree.seq <= last_seq_ || !ApplyTree(canvas_, tree.nodes)) {
        return false;
    }
    last_seq_ = tree.seq;
    canvas_.SetModified(true);
    return true;
}

void CoopReplica::BeginLocalStroke(uint32_t client_ref, int32_t layer_id,
                                   const std::unordered_map<uint64_t, TilePtr>* live_old_tiles) {
    PendingStroke& pending = pending_strokes_[client_ref];
    pending.layer_id = layer_id;
    pending.live_old_tiles = live_old_tiles;
}

void CoopReplica::RememberPending(uint32_t client_ref, int32_t layer_id,
                                  const std::unordered_map<uint64_t, TilePtr>& old_tiles) {
    PendingStroke& pending = pending_strokes_[client_ref];
    // Bases ja rebaseadas durante o traco valem mais que a copia de antes do traco.
    std::unordered_map<uint64_t, TilePtr> rebased = std::move(pending.old_tiles);
    pending.layer_id = layer_id;
    pending.old_tiles = old_tiles;
    for (auto& [key, tile] : rebased) {
        pending.old_tiles[key] = std::move(tile);
    }
    pending.live_old_tiles = nullptr;
    pending.submitted.clear();
    if (const Layer* layer = canvas_.FindLayerById(layer_id)) {
        const auto& tiles = std::as_const(*layer).Grid().Tiles();
        for (const auto& [key, old_tile] : old_tiles) {
            const auto it = tiles.find(key);
            if (it != tiles.end()) {
                pending.submitted.emplace(key, it->second);   // divide; quem pintar por cima copia antes
            }
        }
    }
}

bool CoopReplica::HasPendingOn(int32_t layer_id) const {
    return std::any_of(pending_strokes_.begin(), pending_strokes_.end(),
                       [layer_id](const auto& entry) { return entry.second.layer_id == layer_id; });
}

void CoopReplica::ForgetPending(uint32_t client_ref) {
    pending_strokes_.erase(client_ref);
}

std::vector<std::pair<int32_t, int32_t>> CoopReplica::RollbackPending(uint32_t client_ref) {
    std::vector<std::pair<int32_t, int32_t>> repaint;
    const auto it = pending_strokes_.find(client_ref);
    if (it == pending_strokes_.end()) {
        return repaint;
    }
    Layer* layer = canvas_.FindLayerById(it->second.layer_id);
    if (layer) {
        SparseGrid& grid = layer->Grid();
        for (const auto& [key, old_tile] : it->second.old_tiles) {
            const int32_t tx = SparseGrid::KeyToTileX(key);
            const int32_t ty = SparseGrid::KeyToTileY(key);
            if (!old_tile || old_tile->IsCompletelyTransparent()) {
                grid.RemoveTile(tx, ty);
            } else {
                Tile* target = grid.GetOrCreateTile(tx, ty);
                std::copy(old_tile->Data(), old_tile->Data() + Tile::PIXEL_COUNT, target->Data());
                target->MarkDirty(true);
            }
            repaint.emplace_back(tx, ty);
        }
        layer->BumpRevision();
    }
    pending_strokes_.erase(it);
    return repaint;
}

uint32_t CoopReplica::TileVersion(int32_t layer_id, int32_t tx, int32_t ty) const {
    const auto it = tile_versions_.find({layer_id, tx, ty});
    return (it == tile_versions_.end()) ? 0 : it->second;
}

} // namespace Draw::Coop
