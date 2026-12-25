// CoopAuthority: quanto a sala guarda e aceita. Um pedido de poucos bytes (desfazer, duplicar) não
// pode custar memória sem fim ao anfitrião. Separado de coop_authority.cpp (teto G5).

#include "coop_authority.hpp"

#include "../core/tiles/sparse_grid.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <utility>

namespace Draw::Coop {

namespace {

constexpr size_t kMaxRedoRecords = 64;

template <typename Record>
auto OldestOf(std::deque<Record>& history, uint16_t author) {
    return std::find_if(history.begin(), history.end(),
                        [author](const Record& r) { return r.author == author; });
}

// Teto de memória: sai o registro mais antigo de quem mais guarda, nunca o que acabou de entrar.
template <typename Record, typename HeldTiles>
void TrimToBudget(std::deque<Record>& history, size_t budget, const HeldTiles& held_tiles) {
    while (history.size() > 1) {
        std::map<uint16_t, size_t> held;
        size_t total = 0;
        for (const Record& r : history) {
            const size_t tiles = held_tiles(r);
            held[r.author] += tiles;
            total += tiles;
        }
        if (total <= budget) {
            return;
        }
        const auto heaviest = std::max_element(
            held.begin(), held.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        const auto victim = OldestOf(history, heaviest->first);
        if (victim == std::prev(history.end())) {
            return;
        }
        history.erase(victim);
    }
}

size_t TilesOf(const Layer& layer) {
    return layer.Grid().ActiveTileCount() + layer.MaskGrid().ActiveTileCount() +
           layer.WetGrid().ActiveTileCount();
}

} // namespace

size_t CoopAuthority::HeldTiles(const UndoRecord& record) {
    return static_cast<size_t>(std::count_if(record.tiles.begin(), record.tiles.end(),
                                             [](const UndoTile& t) { return t.old_tile != nullptr; }));
}

void CoopAuthority::PushUndoRecord(UndoRecord record) {
    const uint16_t author = record.author;
    undo_history_.push_back(std::move(record));
    const auto same_author = std::count_if(undo_history_.begin(), undo_history_.end(),
                                           [author](const UndoRecord& r) { return r.author == author; });
    if (static_cast<size_t>(same_author) > kMaxUndoRecordsPerAuthor) {
        undo_history_.erase(OldestOf(undo_history_, author));
    }
    TrimToBudget(undo_history_, undo_tile_budget_, &CoopAuthority::HeldTiles);
}

void CoopAuthority::PushRedoRecord(RedoRecord record) {
    if (redo_history_.size() >= kMaxRedoRecords) {
        redo_history_.pop_front();
    }
    redo_history_.push_back(std::move(record));
    // Guarda os dois lados: o que o refazer devolve e o que desfaz esse refazer depois.
    TrimToBudget(redo_history_, undo_tile_budget_, [](const RedoRecord& r) {
        return HeldTiles(r.undone) +
               static_cast<size_t>(std::count_if(r.tiles.begin(), r.tiles.end(),
                                                 [](const RedoTile& t) { return t.tile != nullptr; }));
    });
}

bool CoopAuthority::HasRoomFor(uint16_t peer, size_t new_layers, const Layer* copied) const {
    if (peer == kHostId) {
        return true;   // o computador é dele
    }
    if (canvas_.LayerCount() + new_layers > kMaxGuestLayerCount) {
        return false;
    }
    if (!copied) {
        return true;
    }
    size_t held = TilesOf(*copied);
    for (size_t i = 0; i < canvas_.LayerCount(); ++i) {
        const Layer& layer = *std::as_const(canvas_).GetLayer(i);
        held += OwnerOf(layer.Id()) == peer ? TilesOf(layer) : 0;
    }
    const auto tiles_along = [](int32_t px) {
        return static_cast<size_t>((px + Tile::SIZE - 1) / Tile::SIZE);
    };
    const size_t sheet = tiles_along(canvas_.Width()) * tiles_along(canvas_.Height());
    return held <= std::max(guest_copy_tiles_, kGuestCopySheets * sheet);
}

} // namespace Draw::Coop
