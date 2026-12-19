#include "renderer.hpp"
#include "../core/effects/blend_modes.hpp"
#include "blend_row.hpp"
#include "tile_pixel_convert.hpp"
#include <algorithm>
#include <bit>
#include <cstring>

// Composição de UM ladrilho: projeção das camadas abaixo da ativa (cache) mais as camadas de cima,
// limitada ao trecho pedido. Separado de renderer.cpp (teto G5).

namespace Draw {

namespace {

// Trecho do ladrilho a compor, em pixels locais (x1/y1 exclusivos).
struct TileSpan {
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = Tile::SIZE;
    int32_t y1 = Tile::SIZE;

    [[nodiscard]] bool IsEmpty() const noexcept { return x1 <= x0 || y1 <= y0; }
    [[nodiscard]] size_t Width() const noexcept { return static_cast<size_t>(x1 - x0); }
    [[nodiscard]] size_t RowStart(int32_t row) const noexcept {
        return static_cast<size_t>(row) * Tile::SIZE + static_cast<size_t>(x0);
    }
};

void ClearSpan(Color32* accum, const TileSpan& span) noexcept {
    for (int32_t row = span.y0; row < span.y1; ++row) {
        std::fill_n(accum + span.RowStart(row), span.Width(), Color32::Transparent());
    }
}

void BlendLayerSpan(const TileRef& ref, Color32* accum, const TileSpan& span) noexcept {
    for (int32_t row = span.y0; row < span.y1; ++row) {
        BlendLayerRow(ref, accum, static_cast<size_t>(row) * Tile::SIZE,
                      static_cast<size_t>(span.x0), span.Width());
    }
}

uint64_t ComputeBaseStackVersion(const std::vector<TileRef>& refs, size_t base_count) noexcept {
    uint64_t base_version = 0;
    for (size_t i = 0; i < base_count; ++i) {
        const TileRef& r = refs[i];
        const uint32_t opacity_bits = std::bit_cast<uint32_t>(r.opacity);
        const uint64_t entry_hash = static_cast<uint64_t>(r.layer_id) * 10007u +
                                    static_cast<uint64_t>(r.mode) * 101u +
                                    static_cast<uint64_t>(opacity_bits) * 2654435761u +
                                    static_cast<uint64_t>(r.layer_revision) * 13337u +
                                    static_cast<uint64_t>(r.tile_revision) * 7919u;
        base_version = (base_version * 31u) ^ entry_hash;
    }
    return base_version;
}

// Copia para `accum`, dentro de `span`, a projeção guardada do ladrilho, se houver uma válida. A
// cópia acontece com o cache travado: outro trabalhador pode gravar nele (e descartar entradas).
bool CopyCachedProjection(LockedProjectionCache& cache,
                          int32_t tx,
                          int32_t ty,
                          int base_top_id,
                          uint64_t base_version,
                          Color32* accum,
                          const TileSpan& span) {
    const std::lock_guard<std::mutex> lock(cache.mutex);
    const Color32* base_projection = cache.cache.GetProjection(tx, ty, base_top_id, base_version);
    if (base_projection == nullptr) {
        return false;
    }
    for (int32_t row = span.y0; row < span.y1; ++row) {
        const size_t start = span.RowStart(row);
        std::memcpy(accum + start, base_projection + start, span.Width() * sizeof(Color32));
    }
    return true;
}

// Deixa em `accum`, dentro de `span`, a projeção das camadas abaixo da ativa e devolve quantas são.
size_t ResolveOrComputeBaseProjection(const Canvas& canvas,
                                      int32_t tx,
                                      int32_t ty,
                                      const std::vector<TileRef>& refs,
                                      Color32* accum,
                                      LockedProjectionCache& cache,
                                      const TileSpan& span) {
    const size_t num_layers = refs.size();
    const int active_canvas_idx = canvas.ActiveLayer() ? static_cast<int>(canvas.ActiveLayerIndex()) : -1;

    size_t base_count = 0;
    if (active_canvas_idx > 0) {
        while (base_count < num_layers &&
               refs[base_count].canvas_layer_idx < static_cast<size_t>(active_canvas_idx)) {
            ++base_count;
        }
    }

    if (base_count == 0) {
        ClearSpan(accum, span);
        return 0;
    }

    const uint64_t base_version = ComputeBaseStackVersion(refs, base_count);
    const int base_top_id = refs[base_count - 1].layer_id;
    if (CopyCachedProjection(cache, tx, ty, base_top_id, base_version, accum, span)) {
        return base_count;
    }

    // O cache guarda o ladrilho inteiro: na falta, a base é composta inteira mesmo que o pedido
    // seja só um trecho. A composição fica fora da trava; só a gravação entra nela.
    const TileSpan whole_tile;
    ClearSpan(accum, whole_tile);
    for (size_t i = 0; i < base_count; ++i) {
        BlendLayerSpan(refs[i], accum, whole_tile);
    }
    const std::lock_guard<std::mutex> lock(cache.mutex);
    cache.cache.StoreProjection(tx, ty, base_top_id, base_version, accum);
    return base_count;
}

} // namespace

void Renderer::CompositeSingleTile(
    const Canvas& canvas,
    int32_t tx, int32_t ty,
    int32_t clip_x0, int32_t clip_x1,
    int32_t clip_y0, int32_t clip_y1,
    const TileSurface& surface,
    bool is_tile_local,
    WorkerScratch& scratch,
    LockedProjectionCache& cache,
    bool resolve_layers
) {
    // Só o trecho pedido é composto e gravado: o resto do ladrilho não entra na superfície.
    const int32_t tile_left = tx * Tile::SIZE;
    const int32_t tile_top = ty * Tile::SIZE;
    TileSpan span;
    span.x0 = std::clamp(clip_x0 - tile_left, 0, Tile::SIZE);
    span.y0 = std::clamp(clip_y0 - tile_top, 0, Tile::SIZE);
    span.x1 = std::clamp(clip_x1 - tile_left, 0, Tile::SIZE);
    span.y1 = std::clamp(clip_y1 - tile_top, 0, Tile::SIZE);
    if (span.IsEmpty()) {
        return;
    }

    if (resolve_layers) {
        ResolveTileLayers(canvas, tx, ty, scratch.refs);
    }
    const size_t num_layers = scratch.refs.size();

    if (num_layers == 1 && surface.premultiplied) {
        const TileRef& only = scratch.refs[0];
        if (only.mode == BlendMode::Normal && only.opacity >= 1.0f &&
            !only.has_layer_color && !only.mask_pixels && !only.clip_pixels) {
            WriteTileSurfaceRegion(tx, ty, tile_left + span.x0, tile_left + span.x1,
                                   tile_top + span.y0, tile_top + span.y1,
                                   only.pixels, surface, is_tile_local);
            return;
        }
    }

    Color32* accum = scratch.composite.data();

    if (num_layers > 0) {
        const size_t start_layer_idx = ResolveOrComputeBaseProjection(
            canvas, tx, ty, scratch.refs, accum, cache, span);

        for (size_t l = start_layer_idx; l < num_layers; ++l) {
            BlendLayerSpan(scratch.refs[l], accum, span);
        }
    } else {
        ClearSpan(accum, span);
    }

    WriteTileSurfaceRegion(tx, ty, tile_left + span.x0, tile_left + span.x1, tile_top + span.y0, tile_top + span.y1,
                           accum, surface, is_tile_local);
}

} // namespace Draw
