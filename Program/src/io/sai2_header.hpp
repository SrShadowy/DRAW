#pragma once

#include "../core/base/types.hpp"
#include <cstring>
#include <cstdint>

namespace Draw {

#pragma pack(push, 1)

// Cabecalho fisico exato de 64 bytes de arquivos .sai2
struct Sai2FileHeader {
    char magic[16];             // "SAI-CANVAS-TYPE0" ou "SAI-CANVAS-REV00"
    uint8_t color_mode;         // 0 = RGB
    uint8_t bit_depth;          // 0 = 8-bit, 1 = 16-bit
    uint8_t unit_type;          // 0 = px, 1 = in, 2 = cm, 3 = mm
    uint8_t resolution_unit;    // 0 = DPI, 1 = DPCM
    uint32_t width;             // 1 <= width <= 100000
    uint32_t height;            // 1 <= height <= 100000
    uint32_t resolution_scaled; // DPI em ponto fixo 16.16
    uint32_t chunk_count;       // Quantidade de entradas no indice
    uint32_t active_layer_id;   // Camada ativa
    uint8_t reserved[16];       // Zeros
    uint32_t bg_color;          // Cor de fundo (0xff808080)
    uint32_t bg_mode;           // Modo de fundo ('norm')
};

// Entrada da tabela de indice (16 bytes)
struct Sai2IndexEntry {
    uint32_t fourcc;
    uint32_t layer_id;
    uint64_t offset;
};

// Cabecalho de bloco LAYR (56 bytes)
struct Sai2LayerHeader {
    uint32_t fourcc;
    uint32_t layer_id;
    uint32_t unk08;
    uint32_t prev_id;
    uint32_t layer_type;
    uint32_t unk20;
    uint32_t unk24;
    int32_t tile_x1;
    int32_t tile_y1;
    int32_t tile_w;
    int32_t tile_h;
    uint32_t blend_mode;
    uint32_t opacity;
    uint32_t flags;
};

#pragma pack(pop)

static_assert(sizeof(Sai2FileHeader) == 64, "Sai2FileHeader deve ter exatamente 64 bytes");
static_assert(sizeof(Sai2IndexEntry) == 16, "Sai2IndexEntry deve ter exatamente 16 bytes");
static_assert(sizeof(Sai2LayerHeader) == 56, "Sai2LayerHeader deve ter exatamente 56 bytes");

class Sai2HeaderValidator {
public:
    static inline Status Validate(const Sai2FileHeader& header) noexcept {
        if (std::memcmp(header.magic, "SAI-CANVAS-TYPE", 15) != 0 &&
            std::memcmp(header.magic, "SAI-CANVAS-REV", 14) != 0) {
            return Status::UnsupportedVersion;
        }

        if (header.width == 0 || header.width > 100000) {
            return Status::CorruptedData;
        }
        if (header.height == 0 || header.height > 100000) {
            return Status::CorruptedData;
        }

        return Status::Success;
    }
};

} // namespace Draw
