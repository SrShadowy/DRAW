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
    Alpha8
};

[[nodiscard]] KraColorSpace ParseKraColorSpace(std::string_view name) noexcept;

// Descomprime um bloco libLZF para `expected_len` bytes em `out`.
[[nodiscard]] bool DecompressLzf(const uint8_t* src,
                                 size_t src_len,
                                 std::vector<uint8_t>& out,
                                 size_t expected_len);

// Decodifica um arquivo binário de camada/máscara do Krita ("VERSION 2") para `grid`.
[[nodiscard]] bool DecodeKraLayerData(const std::vector<uint8_t>& file_bytes,
                                      int32_t offset_x,
                                      int32_t offset_y,
                                      KraColorSpace color_space,
                                      bool is_mask,
                                      SparseGrid& grid);

} // namespace Draw
