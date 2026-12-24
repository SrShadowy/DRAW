#include "sparse_grid.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <thread>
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

// Um ladrilho de destino da translação recebe pedaços de até quatro ladrilhos de origem (2 colunas
// × 2 linhas). `split_*` = primeira coluna/linha do destino que vem do vizinho seguinte.
constexpr int32_t kSourcesPerAxis = 2;
constexpr int kParallelTranslateMinTiles = 32;
constexpr int kMaxTranslateThreads = 4;

struct TranslationSplit {
    int32_t shift_tx = 0;   // ladrilhos inteiros do deslocamento
    int32_t shift_ty = 0;
    int32_t split_x = 0;    // resto em pixels, [0, Tile::SIZE)
    int32_t split_y = 0;
};

struct TranslatedTile {
    uint64_t key = 0;
    const Tile* sources[kSourcesPerAxis][kSourcesPerAxis] = {};   // [linha][coluna]; nullptr = vazio
    TilePtr tile;
};

// Copia (ou zera, sem origem) as colunas [x0, x1) e linhas [y0, y1) do destino.
void WriteTranslatedBlock(Tile& dst, const Tile* src, int32_t x0, int32_t x1, int32_t y0, int32_t y1,
                          int32_t src_x, int32_t src_y) noexcept {
    const size_t bytes = static_cast<size_t>(x1 - x0) * sizeof(Color32);
    if (bytes == 0) {
        return;
    }
    for (int32_t y = y0; y < y1; ++y) {
        Color32* dst_row = dst.Data() + y * Tile::SIZE + x0;
        if (src) {
            std::memcpy(static_cast<void*>(dst_row), src->Data() + (src_y + y - y0) * Tile::SIZE + src_x, bytes);
        } else {
            std::memset(static_cast<void*>(dst_row), 0, bytes);
        }
    }
}

// Monta o ladrilho de destino. Fica sem ladrilho se nada do que chegou nele tem alfa.
void BuildTranslatedTile(TranslatedTile& target, const TranslationSplit& split) {
    auto tile = std::make_shared<Tile>(Tile::Uninitialized{});
    const int32_t sx = split.split_x;
    const int32_t sy = split.split_y;
    const auto& src = target.sources;
    WriteTranslatedBlock(*tile, src[0][0], 0, sx, 0, sy, Tile::SIZE - sx, Tile::SIZE - sy);
    WriteTranslatedBlock(*tile, src[0][1], sx, Tile::SIZE, 0, sy, 0, Tile::SIZE - sy);
    WriteTranslatedBlock(*tile, src[1][0], 0, sx, sy, Tile::SIZE, Tile::SIZE - sx, 0);
    WriteTranslatedBlock(*tile, src[1][1], sx, Tile::SIZE, sy, Tile::SIZE, 0, 0);
    if (!tile->IsCompletelyTransparent()) {
        target.tile = std::move(tile);
    }
}

// Os ladrilhos de destino, cada um com as suas origens (as vazias não entram).
std::vector<TranslatedTile> PlanTranslation(const std::unordered_map<uint64_t, TilePtr>& tiles,
                                            const TranslationSplit& split) {
    std::vector<TranslatedTile> plan;
    std::unordered_map<uint64_t, size_t> index;
    plan.reserve(tiles.size() * kSourcesPerAxis);
    index.reserve(tiles.size() * kSourcesPerAxis);
    const int32_t reach_x = split.split_x > 0 ? 1 : 0;
    const int32_t reach_y = split.split_y > 0 ? 1 : 0;
    for (const auto& [key, tile] : tiles) {
        if (!tile || tile->IsCompletelyTransparent()) {
            continue;
        }
        for (int32_t down = 0; down <= reach_y; ++down) {
            for (int32_t right = 0; right <= reach_x; ++right) {
                const uint64_t dst_key = SparseGrid::MakeKey(SparseGrid::KeyToTileX(key) + split.shift_tx + right,
                                                             SparseGrid::KeyToTileY(key) + split.shift_ty + down);
                const auto [it, inserted] = index.try_emplace(dst_key, plan.size());
                if (inserted) {
                    plan.emplace_back().key = dst_key;
                }
                plan[it->second].sources[1 - down][1 - right] = tile.get();
            }
        }
    }
    return plan;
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

Tile* SparseGrid::SetTile(int32_t tx, int32_t ty, TilePtr tile) {
    TilePtr& slot = tiles_[MakeKey(tx, ty)];
    slot = std::move(tile);
    return slot.get();
}

TilePtr SparseGrid::SharedTile(uint64_t key) const noexcept {
    const auto it = tiles_.find(key);
    return it != tiles_.end() ? it->second : nullptr;
}

TilePtr SparseGrid::SnapshotTile(uint64_t key) const {
    const auto it = tiles_.find(key);
    if (it == tiles_.end() || !it->second) {
        return nullptr;
    }
    return it->second.use_count() > 1 ? it->second : std::make_shared<Tile>(*it->second);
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

    TranslationSplit split;
    split.shift_tx = FloorDivTile(dx, Tile::SIZE);
    split.shift_ty = FloorDivTile(dy, Tile::SIZE);
    split.split_x = dx - split.shift_tx * Tile::SIZE;
    split.split_y = dy - split.shift_ty * Tile::SIZE;

    std::vector<TranslatedTile> plan = PlanTranslation(tiles_, split);
    const int count = static_cast<int>(plan.size());
#if defined(_OPENMP)
    static const int threads =
        std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, kMaxTranslateThreads);
    #pragma omp parallel for schedule(static) num_threads(threads) if(count >= kParallelTranslateMinTiles)
#endif
    for (int i = 0; i < count; ++i) {
        BuildTranslatedTile(plan[static_cast<size_t>(i)], split);
    }

    result.tiles_.reserve(plan.size());
    for (TranslatedTile& target : plan) {
        if (target.tile) {
            result.tiles_.emplace(target.key, std::move(target.tile));
        }
    }
    return result;
}

} // namespace Draw
