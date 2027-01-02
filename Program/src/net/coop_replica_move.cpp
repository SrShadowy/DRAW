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

void CoopReplica::ApplyMove(const CommitMsg& commit, const PendingStroke* confirmed, Layer& layer,
                            AppliedCommit& result) {
    const int32_t plane = commit.layer_id;
    SparseGrid& grid = PlaneGrid(layer, plane);
    // 1. O conteúdo oficial de antes: o daqui, sem o que ainda é só prévia minha.
    std::unordered_set<uint64_t> keys;
    const auto add_keys = [&keys](const std::unordered_map<uint64_t, TilePtr>& tiles) {
        for (const auto& [key, tile] : tiles) {
            keys.insert(key);
        }
    };
    add_keys(grid.Tiles());
    const auto add_preview = [&](const PendingStroke& stroke) {
        if (stroke.layer_id != plane) {
            return;
        }
        add_keys(stroke.old_tiles);
        if (stroke.live_old_tiles) {
            add_keys(*stroke.live_old_tiles);
        }
    };
    if (confirmed) {
        add_preview(*confirmed);
    }
    for (const auto& [ref, stroke] : pending_strokes_) {
        add_preview(stroke);
    }
    SparseGrid before;
    for (const uint64_t key : keys) {
        if (TilePtr tile = OfficialBase(confirmed, layer, plane, key)) {
            before.SetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key), std::move(tile));
        }
    }

    // 2. A mesma conta do anfitrião, e a versão e o CRC de cada ladrilho que mudou.
    SparseGrid after = before.Translated(commit.move.dx, commit.move.dy);
    const int32_t cols = (canvas_.Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t rows = (canvas_.Height() + Tile::SIZE - 1) / Tile::SIZE;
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

    // 3. Para a camada, menos onde um traço meu mais novo cobre: lá vira a base dele.
    add_keys(after.Tiles());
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
