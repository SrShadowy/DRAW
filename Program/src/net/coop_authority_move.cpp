// CoopAuthority: mover por comando (coop_move.hpp), com o desfazer e o refazer dele. Separado de
// coop_authority_c4.cpp (teto G5).

#include "coop_authority.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace Draw::Coop {

std::pair<int32_t, int32_t> CoopAuthority::SheetTiles() const noexcept {
    return {(canvas_.Width() + Tile::SIZE - 1) / Tile::SIZE, (canvas_.Height() + Tile::SIZE - 1) / Tile::SIZE};
}

bool CoopAuthority::CommittedSince(int32_t plane, uint64_t seq) const {
    constexpr int32_t kFirst = std::numeric_limits<int32_t>::min();
    for (auto it = last_commit_seq_.lower_bound({plane, kFirst, kFirst});
         it != last_commit_seq_.end() && std::get<0>(it->first) == plane; ++it) {
        if (it->second > seq) {
            return true;
        }
    }
    return false;
}

std::optional<CommitResult> CoopAuthority::CommitLocalMove(int32_t plane, const SparseGrid& before, PlaneMove move,
                                                           uint64_t stamp) {
    // Com tinta de outro no meio do arraste, o que está na tela não é mais o de antes deslocado.
    if (!LayerEditable(plane) || HasOpenStroke(plane) || CommittedSince(plane, stamp)) {
        return std::nullopt;
    }
    Layer* layer = FindPlaneLayer(canvas_, plane);
    const auto [cols, rows] = SheetTiles();
    const ShiftResult shift = ClipShifted(before, PlaneGrid(*layer, plane), cols, rows);
    return CommitShift(kHostId, 0, CommitKind::Delta, plane, move, before, shift);
}

std::optional<CommitResult> CoopAuthority::ApplyMove(uint16_t peer, uint32_t client_ref, int32_t plane,
                                                     PlaneMove move, std::optional<RejectedReason>& rejection) {
    rejection.reset();
    if (!LayerEditable(plane)) {
        rejection = RejectedReason::NoSuchLayer;
        return std::nullopt;
    }
    if (!CanEdit(peer, plane)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    return ShiftPlane(peer, client_ref, CommitKind::Delta, plane, move);
}

CommitResult CoopAuthority::ShiftPlane(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t plane,
                                       PlaneMove move) {
    Layer* layer = FindPlaneLayer(canvas_, plane);
    SparseGrid& grid = PlaneGrid(*layer, plane);
    const SparseGrid before = grid.ShareTiles();
    grid = before.Translated(move.dx, move.dy);
    if (!IsMaskPlane(plane)) {
        layer->WetGrid() = layer->WetGrid().Translated(move.dx, move.dy);   // a umidade anda com a tinta
    }
    const auto [cols, rows] = SheetTiles();
    const ShiftResult shift = ClipShifted(before, grid, cols, rows);
    layer->BumpRevision();
    return CommitShift(author, client_ref, kind, plane, move, before, shift);
}

CommitResult CoopAuthority::CommitShift(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t plane,
                                        PlaneMove move, const SparseGrid& before, const ShiftResult& shift) {
    CommitResult result = MakeCommit(author, client_ref, kind, plane, shift.changed);
    if (shift.changed.empty()) {
        return result;
    }
    // Com um traço aberto por cima, o ladrilho daqui tem tinta que ninguém recebeu: aí vão os pixels.
    if (!HasOpenStroke(plane)) {
        result.header.move = move;
        result.header.move_crc = CrcOfShift(PlaneGrid(*FindPlaneLayer(canvas_, plane), plane), shift.changed).whole;
        result.header.tile_count = 0;
    }
    if (kind != CommitKind::Delta) {
        return result;   // desfazer e refazer guardam os próprios registros
    }
    UndoRecord record;
    record.seq = result.header.seq;
    record.author = author;
    record.layer_id = plane;
    // Nada se perdeu na borda: desfazer é andar de volta, sem guardar os pixels de antes.
    record.move = shift.lossless ? move : PlaneMove{};
    record.tiles.reserve(shift.changed.size());
    for (size_t i = 0; i < shift.changed.size(); ++i) {
        const auto [tx, ty] = shift.changed[i];
        TilePtr old_tile = shift.lossless ? nullptr : before.SharedTile(SparseGrid::MakeKey(tx, ty));
        record.tiles.push_back({tx, ty, std::move(old_tile), result.versions[i], result.versions[i] - 1});
    }
    PushUndoRecord(std::move(record));
    return result;
}

CommitResult CoopAuthority::ShiftBack(const UndoRecord& record, uint32_t client_ref, CommitKind kind,
                                      PlaneMove move) {
    Layer* layer = FindPlaneLayer(canvas_, record.layer_id);
    SparseGrid& grid = PlaneGrid(*layer, record.layer_id);
    SparseGrid moved;
    for (const UndoTile& t : record.tiles) {
        if (TilePtr tile = grid.SharedTile(SparseGrid::MakeKey(t.tx, t.ty))) {
            moved.SetTile(t.tx, t.ty, std::move(tile));
        }
    }
    const auto& tiles = grid.Tiles();
    const bool alone = std::all_of(tiles.begin(), tiles.end(), [&moved](const auto& entry) {
        return !entry.second || entry.second->IsCompletelyTransparent() || moved.SharedTile(entry.first);
    });
    if (alone) {
        return ShiftPlane(record.author, client_ref, kind, record.layer_id, move);
    }
    const SparseGrid restored = moved.Translated(move.dx, move.dy);
    std::vector<std::pair<int32_t, int32_t>> coords;
    std::unordered_map<uint64_t, TilePtr> before;
    for (const UndoTile& t : record.tiles) {
        const uint64_t key = SparseGrid::MakeKey(t.tx, t.ty);
        coords.emplace_back(t.tx, t.ty);
        before.emplace(key, moved.SharedTile(key));
        TilePtr tile = restored.SharedTile(key);
        if (tile) {
            grid.SetTile(t.tx, t.ty, std::move(tile));
        } else {
            grid.RemoveTile(t.tx, t.ty);
        }
    }
    std::vector<TilePtr> previous = SharedPrevious(record.layer_id, coords, before, BaseNow());
    CommitResult result = MakeCommit(record.author, client_ref, kind, record.layer_id, coords);
    result.previous = std::move(previous);
    layer->BumpRevision();
    return result;
}

CommitResult CoopAuthority::UndoMove(std::deque<UndoRecord>::iterator it, uint32_t client_ref) {
    const UndoRecord undone = std::move(*it);
    undo_history_.erase(it);
    CommitResult result = ShiftBack(undone, client_ref, CommitKind::Undo, undone.move.Reversed());
    RedoRecord redo;
    redo.seq = result.header.seq;
    redo.author = undone.author;
    redo.layer_id = undone.layer_id;
    redo.undone = undone;
    CommitResult restored;   // as versões na ordem de `undone.tiles`, a que RestampPreviousUndo espera
    for (const UndoTile& t : undone.tiles) {
        restored.versions.push_back(TileVersion(undone.layer_id, t.tx, t.ty));
        redo.tiles.push_back({t.tx, t.ty, nullptr, restored.versions.back()});
    }
    RestampPreviousUndo(undone, restored);
    RestampPendingRedos(undone.layer_id, result.tiles, result.versions, nullptr);
    PushRedoRecord(std::move(redo));
    return result;
}

CommitResult CoopAuthority::RedoMove(std::deque<RedoRecord>::iterator it, uint32_t client_ref) {
    const RedoRecord redone = std::move(*it);
    redo_history_.erase(it);
    CommitResult result = ShiftBack(redone.undone, client_ref, CommitKind::Redo, redone.undone.move);
    RestampPendingRedos(redone.layer_id, result.tiles, result.versions, nullptr);
    UndoRecord restored = redone.undone;
    restored.seq = result.header.seq;
    for (size_t i = 0; i < restored.tiles.size() && i < redone.tiles.size(); ++i) {
        UndoTile& t = restored.tiles[i];
        t.previous_version = redone.tiles[i].undone_version;
        t.committed_version = TileVersion(redone.layer_id, t.tx, t.ty);
    }
    PushUndoRecord(std::move(restored));
    return result;
}

} // namespace Draw::Coop
