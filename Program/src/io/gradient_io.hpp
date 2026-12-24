#pragma once

#include "../core/effects/gradient_ramp.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Draw {

// F55 — bloco de degradês. O mesmo formato serve ao FIM do settings.bin e ao fim do pacote de pincéis
// (.drawbrushes): nos dois, uma versão anterior do programa ignora os bytes a mais.
//
// Layout (little-endian): magic[8] | u32 versão | u32 bytes do conteúdo | u32 CRC do conteúdo | conteúdo
//   conteúdo: degradê em uso | u8 quantos presets | presets | u8 formato (linear ou radial)
//   o formato veio depois: sem ele é linear, e quem não o conhece ignora o byte
//   degradê:  u8 bytes do nome | nome | u8 paradas | { u16 posição | u8 origem | u8 r, g, b | u8 opacidade }
inline constexpr char kGradientChunkMagic[8] = {'D', 'R', 'A', 'W', 'G', 'R', 'D', '1'};
inline constexpr uint32_t kGradientChunkVersion = 1;

class GradientIO {
public:
    static void Append(std::vector<uint8_t>& out, const GradientLibrary& library);
    // Ausente, de outra versão, truncado, com CRC errado ou valor inválido = false, sem tocar em `out`.
    [[nodiscard]] static bool Read(const uint8_t* data, size_t size, GradientLibrary& out);
    // Bytes do bloco que começa em `data` (0 se não houver), para achar o seguinte.
    [[nodiscard]] static size_t ChunkBytes(const uint8_t* data, size_t size) noexcept;
};

} // namespace Draw
