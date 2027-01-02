// CoopAuthority: C4 (DELTA_SUBMIT com CAS, undo cooperativo e papel Espectador).
// Separado de coop_authority.cpp (teto G5).

#include "coop_authority.hpp"
#include "coop_tiles.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <utility>
#include <algorithm>
#include <iterator>
#include <unordered_set>

namespace Draw::Coop {

namespace {

TilePtr CloneTileData(const Tile& src) {
    TilePtr copy = std::make_shared<Tile>();
    std::copy(src.Data(), src.Data() + Tile::PIXEL_COUNT, copy->Data());
    return copy;
}

void WriteTile(SparseGrid& grid, int32_t tx, int32_t ty, const TilePtr& tile) {
    if (!tile || tile->IsCompletelyTransparent()) {
        grid.RemoveTile(tx, ty);
        return;
    }
    Tile* target = grid.GetOrCreateTile(tx, ty);
    std::copy(tile->Data(), tile->Data() + Tile::PIXEL_COUNT, target->Data());
    target->MarkDirty(true);
}

TilePtr CloneTileOrNull(const SparseGrid& grid, int32_t tx, int32_t ty) {
    const Tile* existing = grid.GetTile(tx, ty);
    if (!existing || existing->IsCompletelyTransparent()) {
        return nullptr;
    }
    return CloneTileData(*existing);
}

} // namespace

void CoopAuthority::SetSpectator(uint16_t peer, bool spectator) {
    if (peer == kHostId) {
        return;
    }
    if (spectator) {
        spectators_.insert(peer);
    } else {
        spectators_.erase(peer);
    }
}

bool CoopAuthority::IsSpectator(uint16_t peer) const noexcept {
    return peer != kHostId && spectators_.count(peer) != 0;
}

void CoopAuthority::RecordUndo(const CommitResult& result,
                               const std::unordered_map<uint64_t, TilePtr>& old_tiles,
                               const MaskChange& mask) {
    if ((result.tiles.empty() && !mask.Any()) || result.tiles.size() != result.versions.size()) {
        return;
    }
    UndoRecord rec;
    rec.seq = result.header.seq;
    rec.author = result.header.author;
    rec.layer_id = result.header.layer_id;
    rec.mask = mask;
    rec.tiles.reserve(result.tiles.size());
    for (size_t i = 0; i < result.tiles.size(); ++i) {
        const int32_t tx = result.tiles[i].first;
        const int32_t ty = result.tiles[i].second;
        const uint64_t key = SparseGrid::MakeKey(tx, ty);
        const auto it = old_tiles.find(key);
        TilePtr prev = (it != old_tiles.end() && it->second) ? CloneTileData(*it->second) : nullptr;
        rec.tiles.push_back({tx, ty, std::move(prev), result.versions[i], result.versions[i] - 1});
    }
    PushUndoRecord(std::move(rec));
}

bool CoopAuthority::ResolveDeltaDiff(int32_t plane, const DeltaTileEntry& entry, TilePtr& tile) const {
    const uint64_t key = SparseGrid::MakeKey(entry.tx, entry.ty);
    const auto closes_on = [&](const Tile* base) {
        TilePtr content = CloneTileData(*tile);
        ApplyTileDiff(*content, base);
        if (TileCrc32(*content) != entry.content_crc) {
            return false;
        }
        tile = std::move(content);
        return true;
    };
    const auto closes_on_old = [&](const std::unordered_map<uint64_t, TilePtr>& old_tiles) {
        const auto old = old_tiles.find(key);
        return old != old_tiles.end() && closes_on(old->second.get());
    };
    if (closes_on(PlaneGrid(*FindPlaneLayer(canvas_, plane), plane).GetTile(entry.tx, entry.ty))) {
        return true;
    }
    // Traço aberto por cima: o ladrilho daqui tem tinta que o convidado ainda não recebeu, e a base dele é o
    // retrato de antes do traço. Com mais de um traço, a do primeiro que tocou o ladrilho; o CRC diz qual.
    for (const auto& [author, stroke] : strokes_) {
        if (stroke.layer_id == plane &&
            closes_on_old(stroke.copy_engines.empty() ? stroke.engine->StrokeOldTiles() : stroke.gesture_old_tiles)) {
            return true;
        }
    }
    return host_live_tiles_ && host_live_layer_ == plane && closes_on_old(*host_live_tiles_);
}

std::optional<CommitResult> CoopAuthority::ApplyDeltaSubmit(
    uint16_t peer, const DeltaSubmitMsg& msg, std::optional<RejectedReason>& rejection,
    std::vector<std::pair<int32_t, int32_t>>& conflict_tiles) {
    rejection.reset();
    conflict_tiles.clear();
    if (!LayerEditable(msg.layer_id, msg.mask.Any())) {
        rejection = RejectedReason::NoSuchLayer;
        return std::nullopt;
    }
    if (!CanEdit(peer, msg.layer_id)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    Layer* layer = FindPlaneLayer(canvas_, msg.layer_id);
    const int32_t max_tx = (canvas_.Width() + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t max_ty = (canvas_.Height() + Tile::SIZE - 1) / Tile::SIZE;

    // 1. Validacao de limites + duplicatas + CAS por tile antes de decodificar/mutar qualquer pixel.
    std::unordered_set<uint64_t> seen_tiles;
    seen_tiles.reserve(msg.tiles.size());
    for (const DeltaTileEntry& entry : msg.tiles) {
        if (entry.tx < 0 || entry.ty < 0 || entry.tx >= max_tx || entry.ty >= max_ty ||
            !seen_tiles.insert(SparseGrid::MakeKey(entry.tx, entry.ty)).second) {
            rejection = RejectedReason::Invalid;
            return std::nullopt;
        }
        const uint32_t current = TileVersion(msg.layer_id, entry.tx, entry.ty);
        const auto run = author_runs_.find({msg.layer_id, entry.tx, entry.ty});
        const bool only_own_since = current > entry.base_version && run != author_runs_.end() &&
                                    run->second.author == peer &&
                                    run->second.first_version <= entry.base_version + 1;
        if (current != entry.base_version && !only_own_since) {
            conflict_tiles.emplace_back(entry.tx, entry.ty);
        }
    }
    std::vector<std::pair<int32_t, int32_t>> coords;
    coords.reserve(msg.tiles.size());
    for (const DeltaTileEntry& entry : msg.tiles) {
        coords.emplace_back(entry.tx, entry.ty);
    }
    if (!conflict_tiles.empty() || !MaskChangeFits(msg.layer_id, msg.mask, coords)) {
        rejection = RejectedReason::Conflict;
        return std::nullopt;
    }

    // 2. Decodificacao atomica em temporarios.
    std::vector<TilePtr> decoded;
    decoded.reserve(msg.tiles.size());
    for (const DeltaTileEntry& entry : msg.tiles) {
        if (entry.encoding == TileEncoding::Empty) {
            decoded.push_back(nullptr);
            continue;
        }
        TilePtr temp = std::make_shared<Tile>();
        const bool is_diff = entry.encoding == TileEncoding::ZlibXor;
        if (!DecodeTilePayload(is_diff ? TileEncoding::Zlib : entry.encoding, entry.data, *temp)) {
            rejection = RejectedReason::Invalid;
            return std::nullopt;
        }
        if (is_diff && !ResolveDeltaDiff(msg.layer_id, entry, temp)) {
            conflict_tiles.emplace_back(entry.tx, entry.ty);   // a base dele não é a daqui: recebe a certa
        }
        decoded.push_back(std::move(temp));
    }
    if (!conflict_tiles.empty()) {
        rejection = RejectedReason::Conflict;
        return std::nullopt;
    }

    // 3. Captura old_tiles para undo cooperativo, aplica ao Grid oficial e gera CommitResult.
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    SparseGrid& grid = PlaneGrid(*layer, msg.layer_id);
    if (msg.mask.after != MaskState::None) {
        ApplyMaskState(*layer, msg.mask.after);   // a que sai só depois: antes, os retratos do laço
    }
    for (size_t i = 0; i < msg.tiles.size(); ++i) {
        const int32_t tx = msg.tiles[i].tx;
        const int32_t ty = msg.tiles[i].ty;
        old_tiles.emplace(SparseGrid::MakeKey(tx, ty), CloneTileOrNull(grid, tx, ty));
        WriteTile(grid, tx, ty, decoded[i]);
    }
    ApplyMaskState(*layer, msg.mask.after);

    std::vector<TilePtr> previous = SharedPrevious(msg.layer_id, coords, old_tiles, BaseNow());
    CommitResult result = MakeCommit(peer, msg.client_ref, CommitKind::Delta, msg.layer_id, coords);
    result.previous = std::move(previous);
    result.header.mask_state = msg.mask.after;
    result.author_has.assign(coords.size(), 1);   // são os bytes que ele acabou de mandar
    RecordUndo(result, old_tiles, msg.mask);
    return result;
}

std::optional<CommitResult> CoopAuthority::ApplyUndoRequest(
    uint16_t peer, const UndoRequestMsg& request, std::optional<RejectedReason>& rejection) {
    rejection.reset();
    const auto it = std::find_if(undo_history_.begin(), undo_history_.end(),
                                 [&](const UndoRecord& r) { return r.seq == request.target_seq; });
    if (it == undo_history_.end()) {
        rejection = RejectedReason::Conflict;
        return std::nullopt;
    }
    if (it->author != peer || !CanEdit(peer, it->layer_id)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    if (!LayerEditable(it->layer_id, it->mask.Any())) {
        rejection = RejectedReason::NoSuchLayer;
        return std::nullopt;
    }
    for (const UndoTile& t : it->tiles) {
        if (TileVersion(it->layer_id, t.tx, t.ty) != t.committed_version) {
            rejection = RejectedReason::Conflict;
            return std::nullopt;
        }
    }
    std::vector<std::pair<int32_t, int32_t>> coords;
    coords.reserve(it->tiles.size());
    for (const UndoTile& t : it->tiles) {
        coords.emplace_back(t.tx, t.ty);
    }
    const MaskChange mask = it->mask.Reversed();
    if (!MaskChangeFits(it->layer_id, mask, coords)) {
        rejection = RejectedReason::Conflict;
        return std::nullopt;
    }
    if (it->move.Any()) {
        return UndoMove(it, request.client_ref);
    }
    Layer* layer = FindPlaneLayer(canvas_, it->layer_id);
    SparseGrid& grid = PlaneGrid(*layer, it->layer_id);
    // Captura o conteudo DO COMMIT DESFEITO antes de escrever o estado anterior: e exatamente
    // isso que o REDO vai devolver. Sem esta copia o Host nao tem o que refazer.
    RedoRecord redo;
    redo.author = it->author;
    redo.layer_id = it->layer_id;
    redo.undone = *it;
    redo.tiles.reserve(it->tiles.size());
    for (const UndoTile& t : it->tiles) {
        const Tile* current = std::as_const(grid).GetTile(t.tx, t.ty);
        redo.tiles.push_back({t.tx, t.ty, current ? CloneTileData(*current) : nullptr, 0});
    }
    ApplyMaskState(*layer, mask.after);
    for (const UndoTile& t : it->tiles) {
        WriteTile(grid, t.tx, t.ty, t.old_tile);
    }
    const UndoRecord undone = std::move(*it);
    undo_history_.erase(it);
    // O desfazer pesa o mesmo que o traço desfeito: vai só a diferença para o que todos têm.
    std::unordered_map<uint64_t, TilePtr> before;
    for (const RedoTile& t : redo.tiles) {
        before.emplace(SparseGrid::MakeKey(t.tx, t.ty), t.tile);
    }
    std::vector<TilePtr> previous = SharedPrevious(undone.layer_id, coords, before, BaseNow());
    CommitResult result =
        MakeCommit(peer, request.client_ref, CommitKind::Undo, undone.layer_id, coords);
    result.header.mask_state = mask.after;
    result.previous = std::move(previous);
    RestampPreviousUndo(undone, result);
    // Os redos empilhados antes deste tambem passam a valer para a versao nova.
    RestampPendingRedos(undone.layer_id, coords, result.versions, nullptr);
    redo.seq = result.header.seq;
    for (size_t i = 0; i < redo.tiles.size() && i < result.versions.size(); ++i) {
        redo.tiles[i].undone_version = result.versions[i];
    }
    PushRedoRecord(std::move(redo));
    return result;
}

std::optional<CommitResult> CoopAuthority::ApplyRedoRequest(
    uint16_t peer, const RedoRequestMsg& request, std::optional<RejectedReason>& rejection) {
    rejection.reset();
    const auto it = std::find_if(redo_history_.begin(), redo_history_.end(),
                                 [&](const RedoRecord& r) { return r.seq == request.target_seq; });
    if (it == redo_history_.end()) {
        rejection = RejectedReason::Conflict;
        return std::nullopt;
    }
    if (it->author != peer || !CanEdit(peer, it->layer_id)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    if (!LayerEditable(it->layer_id, it->undone.mask.Any())) {
        rejection = RejectedReason::NoSuchLayer;
        return std::nullopt;
    }
    // CAS: ninguem pode ter tocado esses tiles desde o desfazer.
    for (const RedoTile& t : it->tiles) {
        if (TileVersion(it->layer_id, t.tx, t.ty) != t.undone_version) {
            rejection = RejectedReason::Conflict;
            return std::nullopt;
        }
    }
    std::vector<std::pair<int32_t, int32_t>> coords;
    coords.reserve(it->tiles.size());
    for (const RedoTile& t : it->tiles) {
        coords.emplace_back(t.tx, t.ty);
    }
    const MaskChange mask = it->undone.mask;
    if (!MaskChangeFits(it->layer_id, mask, coords)) {
        rejection = RejectedReason::Conflict;
        return std::nullopt;
    }
    if (it->undone.move.Any()) {
        return RedoMove(it, request.client_ref);
    }
    Layer* layer = FindPlaneLayer(canvas_, it->layer_id);
    SparseGrid& grid = PlaneGrid(*layer, it->layer_id);
    ApplyMaskState(*layer, mask.after);
    std::unordered_map<uint64_t, TilePtr> before;
    for (const RedoTile& t : it->tiles) {
        before.emplace(SparseGrid::MakeKey(t.tx, t.ty), CloneTileOrNull(grid, t.tx, t.ty));
        WriteTile(grid, t.tx, t.ty, t.tile);
    }
    std::vector<TilePtr> previous = SharedPrevious(it->layer_id, coords, before, BaseNow());
    CommitResult result =
        MakeCommit(peer, request.client_ref, CommitKind::Redo, it->layer_id, coords);
    result.header.mask_state = mask.after;
    result.previous = std::move(previous);
    RestampPendingRedos(it->layer_id, coords, result.versions, &*it);

    // Os traços de baixo seguem apontando a versão que o desfazer deixou: é a ela que este volta quando
    // for desfeito de novo (previous_version), e RestampPreviousUndo os encontra por ela. Enquanto o
    // refeito estiver por cima, desfazer um de baixo é conflito.
    // O proprio REDO tambem precisa ser desfazivel.
    UndoRecord restored = it->undone;
    restored.seq = result.header.seq;
    restored.author = peer;
    for (size_t i = 0; i < restored.tiles.size() && i < result.versions.size(); ++i) {
        restored.tiles[i].previous_version = it->tiles[i].undone_version;
        restored.tiles[i].committed_version = result.versions[i];
    }
    redo_history_.erase(it);   // antes de guardar: `it` aponta para a fila de refazer
    PushUndoRecord(std::move(restored));
    return result;
}

void CoopAuthority::RestampPendingRedos(int32_t layer_id,
                                        const std::vector<std::pair<int32_t, int32_t>>& coords,
                                        const std::vector<uint32_t>& new_versions,
                                        const RedoRecord* skip) {
    for (RedoRecord& rec : redo_history_) {
        if (&rec == skip || rec.layer_id != layer_id) {
            continue;
        }
        for (size_t i = 0; i < coords.size() && i < new_versions.size(); ++i) {
            for (RedoTile& t : rec.tiles) {
                if (t.tx == coords[i].first && t.ty == coords[i].second) {
                    t.undone_version = new_versions[i];
                }
            }
        }
    }
}

// O desfazer devolveu o conteudo da versao anterior com um numero novo: o registro que produziu
// aquele conteudo passa a valer para o numero novo, senao so o primeiro desfazer seria aceito.
void CoopAuthority::RestampPreviousUndo(const UndoRecord& undone, const CommitResult& restored) {
    for (size_t i = 0; i < undone.tiles.size(); ++i) {
        const UndoTile& tile = undone.tiles[i];
        for (UndoRecord& record : undo_history_) {
            if (record.layer_id != undone.layer_id) {
                continue;
            }
            for (UndoTile& older : record.tiles) {
                if (older.tx == tile.tx && older.ty == tile.ty &&
                    older.committed_version == tile.previous_version) {
                    older.committed_version = restored.versions[i];
                }
            }
        }
    }
}

} // namespace Draw::Coop
