#pragma once

#include "../core/canvas/canvas.hpp"
#include <cstdint>

namespace Draw {

// Superfície de escrita resolvida uma única vez pela thread chamadora.
// `QImage::bits()`/`scanLine()` não são seguros para chamadas concorrentes.
struct TileSurface {
    uint8_t* data = nullptr;
    int32_t bytes_per_line = 0;
    int32_t width = 0;
    int32_t height = 0;
    bool premultiplied = false;
};

// RGBA reto → ARGB32 pré-multiplicado (0xAARRGGBB), `width` pixels: cada canal de cor vira
// c·a/255 arredondado. A Reference é a conta de referência, um pixel por vez; a outra faz 4 pixels
// por vez onde há SSE2 e usa a referência no resto. As duas dão os mesmos bytes: a conta é inteira
// (tests/test_compositor_layers.cpp confere todo par canal × alfa).
void ConvertRowToPremultipliedARGB32Reference(const Color32* src, uint32_t* dst32, int32_t width) noexcept;
void ConvertRowToPremultipliedARGB32(const Color32* src, uint32_t* dst32, int32_t width) noexcept;

// Zera pixels de borda fora dos limites do canvas em um ladrilho de saída.
void ClearTileOutOfBounds(const Canvas& canvas,
                          const TileSurface& surface,
                          int32_t tile_x0,
                          int32_t tile_y0);

// Converte e grava a sub-região [clip_x0, clip_x1) x [clip_y0, clip_y1)
// do buffer acumulador RGBA reto para o formato da superfície destino.
void WriteTileSurfaceRegion(int32_t tx,
                            int32_t ty,
                            int32_t clip_x0,
                            int32_t clip_x1,
                            int32_t clip_y0,
                            int32_t clip_y1,
                            const Color32* accum,
                            const TileSurface& surface,
                            bool is_tile_local);

} // namespace Draw
