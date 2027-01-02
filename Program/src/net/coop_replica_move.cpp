// CoopReplica: um plano inteiro que andou por comando (coop_move.hpp).

#include "coop_replica.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <cstring>
#include <unordered_set>

namespace Draw::Coop {

namespace {

bool SamePixels(const TilePtr& a, const TilePtr& b) noexcept {
    return a == b || (a && b && std::memcmp(a->Data(), b->Data(), Tile::BYTE_SIZE) == 0);
}

} // namespace

bool CoopReplica::WrittenSince(int32_t plane, uint64_t seq) const {
    const auto it = written_seq_.find(plane);
    return it != written_seq_.end() && it->second > seq;
}

SparseGrid CoopReplica::OfficialPlane(const PendingStroke* confirmed, const Layer& layer, int32_t plane) const {
    SparseGrid official;
    const auto add = [&](const std::unordered_map<uint64_t, TilePtr>& tiles) {
        for (const auto& [key, tile] : tiles) {
            if (TilePtr base = OfficialBase(confirmed, layer, plane, key)) {
                official.SetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key), std::move(base));
            }
        }
    };
    const auto add_preview = [&](const PendingStroke& stroke) {
        if (stroke.layer_id != plane) {
            return;
        }
        add(stroke.old_tiles);
        if (stroke.live_old_tiles) {
            add(*stroke.live_old_tiles);
        }
    };
    add(PlaneGrid(layer, plane).Tiles());
    if (confirmed) {
        add_preview(*confirmed);   // um ladrilho que só existe na base: a prévia o apagou daqui
    }
    for (const auto& [ref, stroke] : pending_strokes_) {
        add_preview(stroke);
    }
    return official;
}

void CoopReplica::ApplyMove(const CommitMsg& commit, const PendingStroke* confirmed, Layer& layer,
                            AppliedCommit& result) {
    const int32_t plane = commit.layer_id;
    SparseGrid& grid = PlaneGrid(layer, plane);
    const SparseGrid before = OfficialPlane(confirmed, layer, plane);

    // A mesma conta do anfitrião, e a versão e o CRC de cada ladrilho que mudou.
    SparseGrid after = before.Translated(commit.move.dx, commit.move.dy);
    const auto [cols, rows] = SheetTiles(canvas_);
    const ShiftResult shift = ClipShifted(before, after, cols, rows);
    const ShiftCrc crc = CrcOfShift(after, shift.changed);
    if (crc.whole != commit.move_crc) {
        for (int32_t ty = 0; ty < rows; ++ty) {
            for (int32_t tx = 0; tx < cols; ++tx) {
                result.missing.emplace_back(tx, ty);
            }
        }
        return;
    }
    for (size_t i = 0; i < shift.changed.size(); ++i) {
        const auto [tx, ty] = shift.changed[i];
        official_tiles_[{plane, tx, ty}] = {TileVersion(plane, tx, ty) + 1, crc.tiles[i]};
    }

    // Para a camada, menos onde um traço meu mais novo cobre: lá vira a base dele.
    std::unordered_set<uint64_t> keys;
    const auto add_keys = [&keys](const SparseGrid& source) {
        for (const auto& [key, tile] : source.Tiles()) {
            keys.insert(key);
        }
    };
    add_keys(grid);
    add_keys(before);
    add_keys(after);
    for (const uint64_t key : keys) {
        TilePtr tile = after.SharedTile(key);
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        result.tiles.emplace_back(tx, ty);
        if (RebaseIfPreviewed(plane, key, tile) || SamePixels(grid.SharedTile(key), tile)) {
            continue;
        }
        if (tile) {
            grid.SetTile(tx, ty, std::move(tile));
        } else {
            grid.RemoveTile(tx, ty);
        }
        written_seq_[plane] = commit.seq;
    }
    if (!confirmed && !IsMaskPlane(plane)) {   // a minha já andou com a prévia
        layer.WetGrid() = layer.WetGrid().Translated(commit.move.dx, commit.move.dy);
    }
}

} // namespace Draw::Coop
