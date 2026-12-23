#include "renderer.hpp"
#include "tile_pixel_convert.hpp"
#include "blend_row.hpp"
#include "renderer_layer_ref.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <thread>

namespace Draw {

namespace {

// Número de trabalhadores: todas as threads da máquina, até o teto medido. Quem pede a composição (a
// thread da interface) fica parada esperando o resultado, então reservar um núcleo para ela só
// deixava esse núcleo sem uso (com 2 threads, 1 trabalhador: metade da máquina).
[[nodiscard]] size_t DefaultWorkerCount() noexcept {
    const unsigned int hardware = std::thread::hardware_concurrency();
    const size_t usable = (hardware > 1) ? static_cast<size_t>(hardware) : 1;
    return std::clamp<size_t>(usable, 1, kMaxCompositorWorkers);
}

// Dono determinístico de um ladrilho: escolhe o cache de projeção dele (CacheOf) e o trabalhador
// que começa por ele (RunAffine). O mesmo ladrilho cai sempre no mesmo cache, então a projeção
// permanece quente entre dabs seja quem for que o componha. Com o cache escolhido por quem compõe,
// o ladrilho migrava a cada dab, as camadas de base eram recompostas do zero e o cache perdia todo
// o efeito (medido: 2083 stores contra 1387 com um único trabalhador).
[[nodiscard]] inline size_t TileOwner(int32_t tx, int32_t ty) noexcept {
    uint32_t h = static_cast<uint32_t>(tx) * 73856093u ^
                 static_cast<uint32_t>(ty) * 19349663u;
    h ^= h >> 13;
    h *= 0x85ebca6bu;
    h ^= h >> 16;
    return h;
}

} // namespace

namespace RendererDetail {

const Layer* FindClippingBaseLayer(const Canvas& canvas, size_t layer_idx) noexcept {
    for (size_t b = layer_idx; b > 0; --b) {
        const Layer* cand = canvas.GetLayer(b - 1);
        if (cand && !cand->IsClippingGroup() && cand->Type() != LayerType::Folder) {
            return cand;
        }
    }
    return nullptr;
}

// Uma pasta com contorno aparece na pilha como UMA referência com o conteúdo já composto e
// contornado; as camadas de dentro não entram duas vezes.
bool HasOutlinedFolderAncestor(const Canvas& canvas, const Layer& layer) noexcept {
    int parent_id = layer.ParentFolderId();
    for (int depth = 0; depth < kMaxFolderDepth && parent_id != 0; ++depth) {
        const Layer* parent = canvas.FindLayerById(parent_id);
        if (!parent) {
            break;
        }
        if (parent->HasBorder()) {
            return true;
        }
        parent_id = parent->ParentFolderId();
    }
    return false;
}


// Referência de uma camada de pixels. Usada tanto pela pilha normal quanto pela composição do
// conteúdo de uma pasta com contorno — nesse caso o chamador não aplica o "pulo" de pasta contornada.
bool MakeUnclippedLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                           const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept {
    if (!layer.IsVisible()) {
        return false;
    }
    if (accept && !(*accept)(layer)) {
        return false;
    }
    // F38: visibilidade e opacidade valem pela cadeia inteira de pastas, resolvida uma vez por
    // camada, antes do laço de pixel. Camada na raiz não percorre nada.
    const EffectiveLayerState effective = ResolveEffectiveLayerState(canvas, layer);
    if (!effective.visible || effective.opacity <= 0.0f) {
        return false;
    }

    // Resolução antecipada do ladrilho da camada UMA VEZ por ladrilho.
    const Tile* tile = layer.Grid().GetTile(tx, ty);
    if (!tile || tile->IsCompletelyTransparent()) {
        return false;
    }

    out.pixels = tile->Data();
    out.mode = layer.Mode();
    out.opacity = effective.opacity;
    out.has_layer_color = layer.HasLayerColor();
    out.layer_color = layer.LayerColor();
    out.sub_color = layer.SubColor();
    out.layer_id = layer.Id();
    out.canvas_layer_idx = layer_idx;
    out.layer_revision = layer.Revision();
    out.tile_revision = tile->Revision();

    if (layer.MaskHides()) {
        const Tile* mask_tile = layer.MaskGrid().GetTile(tx, ty);
        if (mask_tile) {
            out.mask_pixels = mask_tile->Data();
        }
    }
    return true;
}

bool MakeLeafLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                      const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept {
    if (!MakeUnclippedLayerRef(canvas, tx, ty, layer_idx, layer, accept, out)) {
        return false;
    }
    if (layer.IsClippingGroup()) {
        const Layer* base = FindClippingBaseLayer(canvas, layer_idx);
        const Tile* base_tile = base ? base->Grid().GetTile(tx, ty) : nullptr;
        if (!base_tile) {
            return false;
        }
        out.clip_pixels = base_tile->Data();
    }
    return true;
}

} // namespace RendererDetail

using RendererDetail::FindClippingBaseLayer;
using RendererDetail::HasOutlinedFolderAncestor;
using RendererDetail::MakeLeafLayerRef;

void Renderer::ResolveTileLayers(const Canvas& canvas, int32_t tx, int32_t ty, std::vector<TileRef>& out_refs,
                                 const LayerFilter* accept) {
    out_refs.clear();
    const size_t layer_count = canvas.LayerCount();

    for (size_t l = 0; l < layer_count; ++l) {
        const Layer* layer = canvas.GetLayer(l);
        if (!layer || !layer->IsVisible()) {
            continue;
        }
        if (layer->Type() == LayerType::Folder) {
            // Com um filtro, a pasta só entra se o próprio chamador a aceitar: ao compor os
            // filhos de uma pasta, o filtro exclui a pasta de fora e não há recursão infinita.
            if (layer->HasBorder() && (!accept || (*accept)(*layer))) {
                AddOutlinedRef(canvas, tx, ty, *layer, accept, out_refs);
            }
            continue;
        }
        // As camadas dentro de uma pasta com contorno já entram na referência sintética dela.
        if (HasOutlinedFolderAncestor(canvas, *layer)) {
            continue;
        }
        if (accept && !(*accept)(*layer)) {
            continue;
        }
        if (layer->HasBorder()) {
            AddOutlinedRef(canvas, tx, ty, *layer, accept, out_refs);
            continue;
        }

        if (TileRef ref{}; MakeLeafLayerRef(canvas, tx, ty, l, *layer, accept, ref)) {
            out_refs.push_back(ref);
        }
    }
}

Renderer::Renderer(size_t worker_count)
    : pool_(worker_count == 0 ? DefaultWorkerCount() : std::clamp<size_t>(worker_count, 1, kMaxCompositorWorkers)) {
    const size_t workers = pool_.WorkerCount();

    caches_.reserve(workers);
    for (size_t i = 0; i < workers; ++i) {
        caches_.push_back(std::make_unique<LockedProjectionCache>(kProjectionCacheTotalBytes / workers));
    }

    scratch_.resize(workers);
    for (auto& s : scratch_) {
        s.refs.reserve(16);
        s.composite.resize(Tile::PIXEL_COUNT);
    }

    SetProjectionCacheBudget(kProjectionCacheTotalBytes);
}

LockedProjectionCache& Renderer::CacheOf(int32_t tx, int32_t ty) noexcept {
    return *caches_[TileOwner(tx, ty) % caches_.size()];
}

void Renderer::SetProjectionCacheBudget(size_t total_bytes) noexcept {
    const size_t workers = pool_.WorkerCount();
    const size_t per_worker = std::clamp(total_bytes / (workers == 0 ? 1 : workers),
                                         kProjectionCacheMinBytesPerWorker,
                                         kProjectionCacheMaxBytesPerWorker);
    projection_cache_budget_ = total_bytes;
    for (auto& cache : caches_) {
        cache->cache.SetMaxMemoryBytes(per_worker);
    }
}

void Renderer::InvalidateProjectionCaches() noexcept {
    for (auto& cache : caches_) {
        cache->cache.InvalidateAll();
    }
}

TileProjectionCache::Stats Renderer::TotalCacheStats() const noexcept {
    TileProjectionCache::Stats total;
    for (const auto& cache : caches_) {
        const auto& s = cache->cache.GetStats();
        total.hits += s.hits;
        total.misses += s.misses;
        total.stores += s.stores;
    }
    return total;
}

void Renderer::ResetCacheStats() noexcept {
    for (auto& cache : caches_) {
        cache->cache.ResetStats();
    }
}

bool Renderer::CompositeTile(const Canvas& canvas, int32_t tx, int32_t ty, TileSurface& surface) {
    if (surface.data == nullptr) {
        return false;
    }
    WorkerScratch& scratch = scratch_.front();
    LockedProjectionCache& cache = CacheOf(tx, ty);

    ResolveTileLayers(canvas, tx, ty, scratch.refs);
    if (scratch.refs.empty()) {
        return false;
    }

    const int32_t tile_x0 = tx * Tile::SIZE;
    const int32_t tile_y0 = ty * Tile::SIZE;
    const int32_t tile_x1 = std::min(canvas.Width(), tile_x0 + Tile::SIZE);
    const int32_t tile_y1 = std::min(canvas.Height(), tile_y0 + Tile::SIZE);

    CompositeSingleTile(canvas, tx, ty, tile_x0, tile_x1, tile_y0, tile_y1,
                        surface, /*is_tile_local=*/true, scratch, cache, /*resolve_layers=*/false);
    ClearTileOutOfBounds(canvas, surface, tile_x0, tile_y0);
    return true;
}

std::vector<uint8_t> Renderer::CompositeTilesInto(
    const Canvas& canvas,
    const std::vector<std::pair<int32_t, int32_t>>& tiles,
    const std::vector<TileSurface>& surfaces,
    const std::vector<RectI>* dirty_rects
) {
    std::vector<uint8_t> has_content(tiles.size(), 0);
    if (tiles.empty()) {
        return has_content;
    }

    pool_.RunAffine(tiles.size(),
                    [&](size_t index) {
                        return TileOwner(tiles[index].first, tiles[index].second);
                    },
                    [&](size_t worker_index, size_t index) {
        if (index >= surfaces.size() || surfaces[index].data == nullptr) {
            return;
        }

        WorkerScratch& scratch = scratch_[worker_index];

        const int32_t tx = tiles[index].first;
        const int32_t ty = tiles[index].second;
        LockedProjectionCache& cache = CacheOf(tx, ty);

        ResolveTileLayers(canvas, tx, ty, scratch.refs);
        has_content[index] = scratch.refs.empty() ? 0u : 1u;
        if (has_content[index] == 0) {
            return;
        }

        const int32_t tile_x0 = tx * Tile::SIZE;
        const int32_t tile_y0 = ty * Tile::SIZE;
        const int32_t tile_x1 = std::min(canvas.Width(), tile_x0 + Tile::SIZE);
        const int32_t tile_y1 = std::min(canvas.Height(), tile_y0 + Tile::SIZE);

        RectI region(tile_x0, tile_y0, tile_x1, tile_y1);
        if (dirty_rects != nullptr && index < dirty_rects->size() && !(*dirty_rects)[index].IsEmpty()) {
            const RectI& dirty = (*dirty_rects)[index];
            region = RectI(std::max(tile_x0, dirty.x0), std::max(tile_y0, dirty.y0),
                           std::min(tile_x1, dirty.x1), std::min(tile_y1, dirty.y1));
            if (region.IsEmpty()) {
                return;
            }
        }

        CompositeSingleTile(canvas, tx, ty, region.x0, region.x1, region.y0, region.y1,
                            surfaces[index], /*is_tile_local=*/true, scratch, cache, /*resolve_layers=*/false);
        ClearTileOutOfBounds(canvas, surfaces[index], tile_x0, tile_y0);
    });

    return has_content;
}

void Renderer::CompositeRect(const Canvas& canvas, TileSurface& surface, const RectI& dirty_rect) {
    if (dirty_rect.IsEmpty() || surface.data == nullptr) {
        return;
    }

    const int32_t min_tx = std::max(0, dirty_rect.x0 / Tile::SIZE);
    const int32_t max_tx = std::min((canvas.Width() - 1) / Tile::SIZE, dirty_rect.x1 / Tile::SIZE);
    const int32_t min_ty = std::max(0, dirty_rect.y0 / Tile::SIZE);
    const int32_t max_ty = std::min((canvas.Height() - 1) / Tile::SIZE, dirty_rect.y1 / Tile::SIZE);
    if (min_tx > max_tx || min_ty > max_ty) {
        return;
    }

    // Cada trabalhador escreve apenas nos ladrilhos que lhe tocam: regiões
    // disjuntas da imagem, sem sincronização por pixel.
    pool_.Run(static_cast<size_t>(max_ty - min_ty + 1) * static_cast<size_t>(max_tx - min_tx + 1),
              [&](size_t worker_index, size_t index) {
        WorkerScratch& scratch = scratch_[worker_index];

        const int32_t columns = max_tx - min_tx + 1;
        const int32_t ty = min_ty + static_cast<int32_t>(index / static_cast<size_t>(columns));
        const int32_t tx = min_tx + static_cast<int32_t>(index % static_cast<size_t>(columns));
        LockedProjectionCache& cache = CacheOf(tx, ty);

        const int32_t tile_x0 = tx * Tile::SIZE;
        const int32_t tile_y0 = ty * Tile::SIZE;
        const int32_t tile_x1 = std::min(surface.width, tile_x0 + Tile::SIZE);
        const int32_t tile_y1 = std::min(surface.height, tile_y0 + Tile::SIZE);
        if (tile_x0 >= surface.width || tile_y0 >= surface.height) {
            return;
        }

        const int32_t valid_x0 = std::max(tile_x0, dirty_rect.x0);
        const int32_t valid_x1 = std::min(tile_x1, dirty_rect.x1 + 1);
        const int32_t valid_y0 = std::max(tile_y0, dirty_rect.y0);
        const int32_t valid_y1 = std::min(tile_y1, dirty_rect.y1 + 1);
        if (valid_x0 >= valid_x1 || valid_y0 >= valid_y1) {
            return;
        }

        CompositeSingleTile(canvas, tx, ty, valid_x0, valid_x1, valid_y0, valid_y1,
                            surface, /*is_tile_local=*/false, scratch, cache);
    });
}

void Renderer::CompositeTiles(const Canvas& canvas, TileSurface& surface,
                              const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles) {
    if (dirty_tiles.empty() || surface.data == nullptr) {
        return;
    }

    pool_.RunAffine(dirty_tiles.size(),
                    [&](size_t index) {
                        return TileOwner(dirty_tiles[index].first, dirty_tiles[index].second);
                    },
                    [&](size_t worker_index, size_t index) {
        WorkerScratch& scratch = scratch_[worker_index];

        const int32_t tx = dirty_tiles[index].first;
        const int32_t ty = dirty_tiles[index].second;
        LockedProjectionCache& cache = CacheOf(tx, ty);
        const int32_t tile_x0 = tx * Tile::SIZE;
        const int32_t tile_y0 = ty * Tile::SIZE;
        if (tile_x0 >= surface.width || tile_y0 >= surface.height) {
            return;
        }

        const int32_t tile_x1 = std::min(surface.width, tile_x0 + Tile::SIZE);
        const int32_t tile_y1 = std::min(surface.height, tile_y0 + Tile::SIZE);

        CompositeSingleTile(canvas, tx, ty, tile_x0, tile_x1, tile_y0, tile_y1,
                            surface, /*is_tile_local=*/false, scratch, cache);
    });
}

} // namespace Draw
