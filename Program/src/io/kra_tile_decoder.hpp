#pragma once

#include "../core/tiles/sparse_grid.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Draw {

enum class KraColorSpace : uint8_t {
    Rgba8 = 0,
    Rgba16,
    GrayA8,
    GrayA16,
    Alpha8,
    Unsupported   // CMYK, Lab, ponto flutuante...: ler como RGB daria lixo
};

[[nodiscard]] KraColorSpace ParseKraColorSpace(std::string_view name) noexcept;

// Descomprime um bloco libLZF para `expected_len` bytes em `out`.
[[nodiscard]] bool DecompressLzf(const uint8_t* src,
                                 size_t src_len,
                                 std::vector<uint8_t>& out,
                                 size_t expected_len);

// Como ler um arquivo de camada ou máscara, e onde ele cai no canvas.
struct KraPlane {
    int32_t offset_x = 0;
    int32_t offset_y = 0;
    int32_t canvas_w = 0;
    int32_t canvas_h = 0;
    KraColorSpace color_space = KraColorSpace::Rgba8;
    bool is_mask = false;   // seleção do Krita (255 = mostra) para a máscara do DRAW (alfa = esconde)
    bool linear_light = false;   // cor em luz linear (perfil da camada): converte para sRGB
    // O pixel de onde não há ladrilho (arquivo ".defaultpixel"): camada de fundo, máscara que
    // esconde tudo em volta. Vazio = transparente.
    std::vector<uint8_t> default_pixel;
};

// Decodifica um arquivo binário de camada/máscara do Krita ("VERSION 2") para `grid`.
// Entra só o que cai no canvas. false = arquivo danificado; o que deu para ler antes fica na grade.
[[nodiscard]] bool DecodeKraLayerData(const std::vector<uint8_t>& file_bytes,
                                      const KraPlane& plane,
                                      SparseGrid& grid);

} // namespace Draw
