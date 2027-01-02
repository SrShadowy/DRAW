// CoopReplica: o que saiu daqui e o Host ainda não confirmou (prévia de traço, delta, máscara).
// Separado de coop_replica.cpp (teto G5).

#include "coop_replica.hpp"
#include "coop_tiles.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <algorithm>
#include <utility>

namespace Draw::Coop {

void CoopReplica::RememberPending(uint32_t client_ref, int32_t layer_id,
                                  const std::unordered_map<uint64_t, TilePtr>& old_tiles,
                                  const MaskChange& mask) {
    PendingStroke& pending = pending_strokes_[client_ref];
    // Bases ja rebaseadas durante o traco valem mais que a copia de antes do traco.
    std::unordered_map<uint64_t, TilePtr> rebased = std::move(pending.old_tiles);
    pending.layer_id = layer_id;
    pending.old_tiles = old_tiles;
    for (auto& [key, tile] : rebased) {
        pending.old_tiles[key] = std::move(tile);
    }
    pending.live_old_tiles = nullptr;
    pending.mask = mask;
    pending.submitted.clear();
    if (const Layer* layer = FindPlaneLayer(std::as_const(canvas_), layer_id)) {
        const auto& tiles = PlaneGrid(*layer, layer_id).Tiles();
        for (const auto& [key, old_tile] : old_tiles) {
            const auto it = tiles.find(key);
            if (it != tiles.end()) {
                pending.submitted.emplace(key, it->second);   // divide; quem pintar por cima copia antes
            }
        }
    }
}

const Tile* CoopReplica::DeltaBase(int32_t plane, int32_t tx, int32_t ty,
                                   const std::unordered_map<uint64_t, TilePtr>& old_tiles) const {
    const uint64_t key = SparseGrid::MakeKey(tx, ty);
    const auto old = old_tiles.find(key);
    if (old == old_tiles.end() || !old->second) {
        return nullptr;
    }
    // Com algo meu a caminho, o que o Host terá na hora de aplicar depende da resposta dele.
    const bool unconfirmed = std::any_of(pending_strokes_.begin(), pending_strokes_.end(), [&](const auto& entry) {
        return entry.second.layer_id == plane && entry.second.Touches(key);
    });
    if (unconfirmed || requests_.AwaitingReply()) {
        return nullptr;
    }
    // O retrato é de quando a ferramenta começou: um commit de outro pode ter chegado depois.
    const auto official = official_tiles_.find({plane, tx, ty});
    const bool current = official == official_tiles_.end() || !official->second.crc ||
                         *official->second.crc == TileCrc32(*old->second);
    return current ? old->second.get() : nullptr;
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
    const int32_t plane = it->second.layer_id;
    Layer* layer = FindPlaneLayer(canvas_, plane);
    if (layer) {
        // Uma mudança mais nova da máscara ainda está de pé: o estado de antes passa a ser a base dela.
        const auto newer = std::find_if(std::next(it), pending_strokes_.end(), [plane](const auto& entry) {
            return entry.second.layer_id == plane && entry.second.mask.Any();
        });
        if (it->second.mask.Any() && newer != pending_strokes_.end()) {
            newer->second.mask.before = it->second.mask.before;
        } else {
            // Com a máscara tirada só daqui, o que os outros pintaram nela continuou chegando: volta junto.
            SparseGrid received = layer->MaskGrid().ShareTiles();
            ApplyMaskState(*layer, it->second.mask.before);
            if (it->second.mask.Any() && layer->HasMask()) {
                layer->MaskGrid() = std::move(received);
            }
        }
        SparseGrid& grid = PlaneGrid(*layer, plane);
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

bool CoopReplica::PendingChangesMask(uint32_t client_ref) const {
    const auto it = pending_strokes_.find(client_ref);
    return it != pending_strokes_.end() && it->second.mask.Any();
}

void CoopReplica::AdoptMaskState(Layer& layer, int32_t plane, MaskState state) {
    if (state == MaskState::Unchanged) {
        return;
    }
    PendingStroke* mine = nullptr;
    for (auto& [ref, pending] : pending_strokes_) {   // do mais antigo ao mais novo
        if (pending.layer_id != plane) {
            continue;
        }
        if (state == MaskState::None) {   // sem máscara não há ladrilho a que voltar
            for (auto& [key, base] : pending.old_tiles) {
                base = nullptr;
            }
        }
        if (!mine && pending.mask.Any()) {
            mine = &pending;
        }
    }
    if (mine) {
        mine->mask.before = state;
        return;
    }
    ApplyMaskState(layer, state);
}

} // namespace Draw::Coop
