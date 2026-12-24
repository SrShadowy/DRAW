#pragma once

#include "brush_params.hpp"
#include <array>

namespace Draw {

// Espaços de mistura do dedo. Em todos eles a mistura é uma média PONDERADA LINEAR do vetor
// codificado: o acumulador do dedo só soma vetores e decodifica na hora de pintar.
//   Regular    — sRGB direto (o comportamento de sempre).
//   Perceptual — raiz cúbica dos cones LMS (equivale a interpolar em OKLab): o meio do caminho
//                não escurece nem acinzenta.
//   Pigment    — média geométrica de reflectância em kMixBands faixas: mistura subtrativa, como
//                tinta (azul + amarelo = verde).
inline constexpr int kMixBands = 6;
using MixVector = std::array<float, kMixBands>;   // canais não usados pelo espaço ficam em zero

[[nodiscard]] MixVector EncodeMix(ColorMixMode mode, Color32 color) noexcept;

// out = {r, g, b} em sRGB [0, 255], sem quantizar.
void DecodeMix(ColorMixMode mode, const MixVector& value, std::array<double, 3>& out) noexcept;

// A mesma volta em float (é a precisão da conta; a versão acima só converte), com uma quarta posição livre:
// cabe num registrador de quatro.
struct alignas(16) MixRgb : std::array<float, 4> {};
void DecodeMix(ColorMixMode mode, const MixVector& value, MixRgb& out) noexcept;

// As constantes dos espaços de mistura, para quem refaz a conta fora daqui (o carimbo pela placa
// de vídeo, F64d): peso de (R, G, B) linear em cada faixa do pigmento, a volta das faixas para RGB,
// a reflectância mínima e as matrizes RGB linear <-> cones LMS do espaço perceptual (por linhas).
struct MixSpaceConstants {
    std::array<std::array<float, 3>, kMixBands> band_weights{};
    std::array<std::array<float, kMixBands>, 3> bands_to_rgb{};
    float reflectance_floor = 0;
    std::array<std::array<float, 3>, 3> rgb_to_lms{};
    std::array<std::array<float, 3>, 3> lms_to_rgb{};
};
[[nodiscard]] const MixSpaceConstants& MixSpace() noexcept;

// Mistura opaca de duas cores: t = 0 devolve `a`, t = 1 devolve `b` (alfa de `a`).
[[nodiscard]] Color32 MixColors(ColorMixMode mode, Color32 a, Color32 b, double t) noexcept;

// Cores se repetem muito dentro de um dab: cache direto das codificações, para não recalculá-las.
class EncodeMemo {
public:
    explicit EncodeMemo(ColorMixMode m) noexcept : mode(m) {}

    const MixVector& Get(Color32 c) noexcept {
        // O byte alto marca a entrada como preenchida (0 = vazia).
        const uint32_t key = 0x01000000u | (static_cast<uint32_t>(c.r) << 16) |
                             (static_cast<uint32_t>(c.g) << 8) | c.b;
        if (key == last_key_) {
            return last_value_;
        }
        Entry& entry = entries_[(key * 0x9e3779b1u) >> (32 - kSlotBits)];
        if (entry.key != key) {
            entry.key = key;
            entry.value = EncodeMix(mode, c);
        }
        last_key_ = key;
        last_value_ = entry.value;
        return entry.value;
    }

    const ColorMixMode mode;

private:
    static constexpr int kSlotBits = 8;
    struct Entry {
        uint32_t key = 0;
        MixVector value{};
    };
    uint32_t last_key_ = 0;
    MixVector last_value_{};
    std::array<Entry, 1 << kSlotBits> entries_{};
};

[[nodiscard]] inline EncodeMemo& ThreadEncodeMemo(ColorMixMode mode) noexcept {
    thread_local EncodeMemo memos[3] = {
        EncodeMemo(ColorMixMode::Regular),
        EncodeMemo(ColorMixMode::Perceptual),
        EncodeMemo(ColorMixMode::Pigment),
    };
    return memos[static_cast<size_t>(mode)];
}

} // namespace Draw
