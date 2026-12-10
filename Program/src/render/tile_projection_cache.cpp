#include "tile_projection_cache.hpp"
#include <cstring>

namespace Draw {

TileProjectionCache::TileProjectionCache(size_t max_bytes) noexcept
    : max_bytes_(max_bytes) {}

const Color32* TileProjectionCache::GetProjection(int32_t tx, int32_t ty, int up_to_layer_id, uint64_t stack_version) {
    uint64_t key = MakeTileKey(tx, ty);
    auto it = index_.find(key);
    if (it == index_.end()) {
        ++stats_.misses;
        return nullptr;
    }

    auto list_it = it->second;
    if (list_it->up_to_layer_id != up_to_layer_id || list_it->stack_version != stack_version) {
        ++stats_.misses;
        return nullptr;
    }

    ++stats_.hits;

    // Move para frente da lista LRU
    if (list_it != lru_list_.begin()) {
        lru_list_.splice(lru_list_.begin(), lru_list_, list_it);
    }
    return list_it->pixels.data();
}

void TileProjectionCache::StoreProjection(int32_t tx, int32_t ty, int up_to_layer_id, uint64_t stack_version, const Color32* data) {
    if (!data) {
        return;
    }
    ++stats_.stores;
    uint64_t key = MakeTileKey(tx, ty);
    auto it = index_.find(key);

    if (it != index_.end()) {
        auto list_it = it->second;
        list_it->up_to_layer_id = up_to_layer_id;
        list_it->stack_version = stack_version;
        std::memcpy(list_it->pixels.data(), data, Tile::BYTE_SIZE);
        if (list_it != lru_list_.begin()) {
            lru_list_.splice(lru_list_.begin(), lru_list_, list_it);
        }
        return;
    }

    // Nova entrada
    ProjectionEntry entry;
    entry.key = key;
    entry.up_to_layer_id = up_to_layer_id;
    entry.stack_version = stack_version;
    entry.pixels.resize(Tile::PIXEL_COUNT);
    std::memcpy(entry.pixels.data(), data, Tile::BYTE_SIZE);

    lru_list_.push_front(std::move(entry));
    index_[key] = lru_list_.begin();
    current_bytes_ += Tile::BYTE_SIZE;

    EvictUntilWithinBudget();
}

void TileProjectionCache::InvalidateTile(int32_t tx, int32_t ty) noexcept {
    uint64_t key = MakeTileKey(tx, ty);
    auto it = index_.find(key);
    if (it != index_.end()) {
        lru_list_.erase(it->second);
        index_.erase(it);
        if (current_bytes_ >= Tile::BYTE_SIZE) {
            current_bytes_ -= Tile::BYTE_SIZE;
        } else {
            current_bytes_ = 0;
        }
    }
}

void TileProjectionCache::InvalidateAll() noexcept {
    lru_list_.clear();
    index_.clear();
    current_bytes_ = 0;
}

void TileProjectionCache::EvictUntilWithinBudget() {
    while (current_bytes_ > max_bytes_ && !lru_list_.empty()) {
        auto last = --lru_list_.end();
        index_.erase(last->key);
        lru_list_.pop_back();
        if (current_bytes_ >= Tile::BYTE_SIZE) {
            current_bytes_ -= Tile::BYTE_SIZE;
        } else {
            current_bytes_ = 0;
        }
    }
}

} // namespace Draw
