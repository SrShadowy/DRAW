#include "sparse_grid.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace Draw {

namespace {

int32_t FloorDivTile(int32_t val, int32_t d) noexcept {
    int32_t q = val / d;
    const int32_t r = val % d;
    if (r != 0 && ((r < 0) ^ (d < 0))) {
        --q;
    }
    return q;
}

void BlitShiftedTile(const Tile& src_tile,
                     int32_t tx,
                     int32_t ty,
                     int32_t dx,
                     int32_t dy,
                     SparseGrid& result) {
    const int32_t dst_x0 = tx * Tile::SIZE + dx;
    const int32_t dst_y0 = ty * Tile::SIZE + dy;
    const int32_t dst_x1 = dst_x0 + Tile::SIZE - 1;
    const int32_t dst_y1 = dst_y0 + Tile::SIZE - 1;

    const int32_t dtx0 = FloorDivTile(dst_x0, Tile::SIZE);
    const int32_t dtx1 = FloorDivTile(dst_x1, Tile::SIZE);
    const int32_t dty0 = FloorDivTile(dst_y0, Tile::SIZE);
    const int32_t dty1 = FloorDivTile(dst_y1, Tile::SIZE);

    for (int32_t dty = dty0; dty <= dty1; ++dty) {
        const int32_t tile_top = dty * Tile::SIZE;
        const int32_t iy0 = std::max(dst_y0, tile_top);
        const int32_t iy1 = std::min(dst_y1, tile_top + Tile::SIZE - 1);
        if (iy0 > iy1) {
            continue;
        }

        for (int32_t dtx = dtx0; dtx <= dtx1; ++dtx) {
            const int32_t tile_left = dtx * Tile::SIZE;
            const int32_t ix0 = std::max(dst_x0, tile_left);
            const int32_t ix1 = std::min(dst_x1, tile_left + Tile::SIZE - 1);
            if (ix0 > ix1) {
                continue;
            }

            Tile* dst_tile = result.GetOrCreateTile(dtx, dty);
            if (!dst_tile) {
                continue;
            }

            const int32_t block_w = ix1 - ix0 + 1;
            const int32_t sx0 = ix0 - dst_x0;
            const int32_t ddx0 = ix0 - tile_left;

            for (int32_t y = iy0; y <= iy1; ++y) {
                const int32_t sy = y - dst_y0;
                const int32_t ddy = y - tile_top;
                const Color32* src_row = src_tile.Data() + sy * Tile::SIZE + sx0;
                Color32* dst_row = dst_tile->Data() + ddy * Tile::SIZE + ddx0;
                std::memcpy(dst_row, src_row, static_cast<size_t>(block_w) * sizeof(Color32));
            }
        }
    }
}

} // namespace

SparseGrid::SparseGrid(const SparseGrid& other) {
    for (const auto& [k, t] : other.tiles_) {
        if (t) {
            tiles_.emplace(k, std::make_shared<Tile>(*t));
        }
    }
}

SparseGrid& SparseGrid::operator=(const SparseGrid& other) {
    if (this != &other) {
        tiles_.clear();
        for (const auto& [k, t] : other.tiles_) {
            if (t) {
                tiles_.emplace(k, std::make_shared<Tile>(*t));
            }
        }
    }
    return *this;
}

SparseGrid SparseGrid::ShareTiles() const {
    SparseGrid shared;
    shared.tiles_ = tiles_;
    return shared;
}

Tile* SparseGrid::WritableTile(TilePtr& tile) {
    // Dividido = outro dono além desta grade: uma grade de ShareTiles, ou quem guardou o TilePtr de
    // Tiles() para ler depois (miniatura da camada). Fora isso cada grade é dona única dos seus.
    if (tile && tile.use_count() > 1) {
        tile = std::make_shared<Tile>(*tile);
    }
    return tile.get();
}

Tile* SparseGrid::GetTile(int32_t tx, int32_t ty) {
    const uint64_t key = MakeKey(tx, ty);
    auto it = tiles_.find(key);
    if (it != tiles_.end()) {
        return WritableTile(it->second);
    }
    return nullptr;
}

const Tile* SparseGrid::GetTile(int32_t tx, int32_t ty) const noexcept {
    const uint64_t key = MakeKey(tx, ty);
    auto it = tiles_.find(key);
    if (it != tiles_.end()) {
        return it->second.get();
    }
    return nullptr;
}

Tile* SparseGrid::GetOrCreateTile(int32_t tx, int32_t ty) {
    const uint64_t key = MakeKey(tx, ty);
    auto it = tiles_.find(key);
    if (it != tiles_.end()) {
        return WritableTile(it->second);
    }
    auto tile = std::make_shared<Tile>();
    Tile* ptr = tile.get();
    tiles_.emplace(key, std::move(tile));
    return ptr;
}

Tile* SparseGrid::InsertTile(int32_t tx, int32_t ty, TilePtr tile) {
    const auto [it, inserted] = tiles_.try_emplace(MakeKey(tx, ty), std::move(tile));
    return inserted ? it->second.get() : WritableTile(it->second);
}

void SparseGrid::RemoveTile(int32_t tx, int32_t ty) noexcept {
    tiles_.erase(MakeKey(tx, ty));
}

Color32 SparseGrid::GetPixel(int32_t x, int32_t y) const noexcept {
    const int32_t tx = x >> Tile::COORD_SHIFT;
    const int32_t ty = y >> Tile::COORD_SHIFT;
    const Tile* tile = GetTile(tx, ty);
    if (!tile) {
        return Color32::Transparent();
    }
    const int32_t px = x - (tx * Tile::SIZE);
    const int32_t py = y - (ty * Tile::SIZE);
    return tile->GetPixel(px, py);
}

void SparseGrid::SetPixel(int32_t x, int32_t y, Color32 color) {
    const int32_t tx = x >> Tile::COORD_SHIFT;
    const int32_t ty = y >> Tile::COORD_SHIFT;
    const int32_t px = x - (tx * Tile::SIZE);
    const int32_t py = y - (ty * Tile::SIZE);

    if (color == Color32::Transparent()) {
        Tile* tile = GetTile(tx, ty);
        if (tile) {
            tile->SetPixel(px, py, color);
            tile->MarkDirty();
        }
        return;
    }

    Tile* tile = GetOrCreateTile(tx, ty);
    tile->SetPixel(px, py, color);
    tile->MarkDirty();
}

void SparseGrid::ForEachTile(const std::function<void(int32_t tx, int32_t ty, Tile& tile)>& fn) {
    for (auto& [key, tilePtr] : tiles_) {
        if (tilePtr) {
            fn(KeyToTileX(key), KeyToTileY(key), *WritableTile(tilePtr));
        }
    }
}

void SparseGrid::ForEachTileConst(const std::function<void(int32_t tx, int32_t ty, const Tile& tile)>& fn) const {
    for (const auto& [key, tilePtr] : tiles_) {
        if (tilePtr) {
            fn(KeyToTileX(key), KeyToTileY(key), *tilePtr);
        }
    }
}

void SparseGrid::Clear() noexcept {
    tiles_.clear();
}

size_t SparseGrid::PruneEmptyTiles() noexcept {
    size_t removed = 0;
    for (auto it = tiles_.begin(); it != tiles_.end(); ) {
        if (!it->second || it->second->IsCompletelyTransparent()) {
            it = tiles_.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    if (removed > 0) {
        Tile::ReleasePooledBuffers();
#if defined(__GLIBC__)
        malloc_trim(0);
#endif
    }
    return removed;
}

RectI SparseGrid::ContentBounds() const noexcept {
    int min_x = std::numeric_limits<int>::max();
    int min_y = std::numeric_limits<int>::max();
    int max_x = std::numeric_limits<int>::min();
    int max_y = std::numeric_limits<int>::min();
    bool has_content = false;

    for (const auto& [key, tilePtr] : tiles_) {
        if (!tilePtr || tilePtr->IsCompletelyTransparent()) {
            continue;
        }
        const int32_t base_x = KeyToTileX(key) * Tile::SIZE;
        const int32_t base_y = KeyToTileY(key) * Tile::SIZE;
        const Color32* data = tilePtr->Data();

        for (int32_t py = 0; py < Tile::SIZE; ++py) {
            const int32_t cy = base_y + py;
            const Color32* row = &data[py * Tile::SIZE];
            for (int32_t px = 0; px < Tile::SIZE; ++px) {
                if (row[px].a > 0) {
                    const int32_t cx = base_x + px;
                    min_x = std::min(min_x, cx);
                    min_y = std::min(min_y, cy);
                    max_x = std::max(max_x, cx + 1);
                    max_y = std::max(max_y, cy + 1);
                    has_content = true;
                }
            }
        }
    }

    if (has_content && max_x > min_x && max_y > min_y) {
        return RectI(min_x, min_y, max_x, max_y);
    }
    return RectI();
}

SparseGrid SparseGrid::Translated(int32_t dx, int32_t dy) const {
    // Sem deslocamento, e no deslocamento de ladrilhos inteiros, o conteúdo de cada ladrilho não
    // muda: a grade nova DIVIDE os ladrilhos com esta (ver ShareTiles) em vez de copiar 256 KB
    // por ladrilho. Quem escrever num deles depois copia antes.
    if (dx == 0 && dy == 0) {
        return ShareTiles();
    }

    SparseGrid result;
    if (tiles_.empty()) {
        return result;
    }

    if ((dx % Tile::SIZE) == 0 && (dy % Tile::SIZE) == 0) {
        const int32_t shift_tx = dx / Tile::SIZE;
        const int32_t shift_ty = dy / Tile::SIZE;
        for (const auto& [k, tile_ptr] : tiles_) {
            if (!tile_ptr) {
                continue;
            }
            const int32_t tx = KeyToTileX(k) + shift_tx;
            const int32_t ty = KeyToTileY(k) + shift_ty;
            result.tiles_[MakeKey(tx, ty)] = tile_ptr;
        }
        return result;
    }

    for (const auto& [k, tile_ptr] : tiles_) {
        if (!tile_ptr || tile_ptr->IsCompletelyTransparent()) {
            continue;
        }
        BlitShiftedTile(*tile_ptr, KeyToTileX(k), KeyToTileY(k), dx, dy, result);
    }

    result.PruneEmptyTiles();
    return result;
}

} // namespace Draw
