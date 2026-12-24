#pragma once

#include "../base/types.hpp"
#include <algorithm>

namespace Draw {

// As contas de um pixel que não envolvem opacidade: a cor nova da origem nos modos que olham a cor
// inteira (*Source) e o canal misturado dos modos de contraste (Mix*). BlendMath põe a composição com
// alfa em volta delas.
class BlendPixelMath {
public:
    static constexpr float kZeroF = 0.0f;
    static constexpr float kUnitF = 1.0f;
    static constexpr float kInv255 = kUnitF / 255.0f;
    // Pesos de luminância (BT.601) dos modos Cor e Limiar 1-bit.
    static constexpr float kLumaRed = 0.299f;
    static constexpr float kLumaGreen = 0.587f;
    static constexpr float kLumaBlue = 0.114f;

    // kLumaRed * r + kLumaGreen * g + kLumaBlue * b, nesta ordem (a versão SSE2 repete a ordem).
    static inline float Luma(float r, float g, float b) noexcept {
        return kLumaRed * r + kLumaGreen * g + kLumaBlue * b;
    }

    // Canais em ponto flutuante, para as contas dos modos que olham a cor inteira.
    struct Rgb {
        float r;
        float g;
        float b;
    };

    // Saturação dos modos não separáveis: máx - mín.
    static inline float Saturation(Color32 c) noexcept {
        const float r = c.r;
        const float g = c.g;
        const float b = c.b;
        return std::max(r, std::max(g, b)) - std::min(r, std::min(g, b));
    }

    // A matiz de `hue` com a saturação `sat` e a luminância `target`; o que passar de 0..255 volta para
    // dentro mantendo a luminância (SetSat, SetLum e ClipColor dos modos não separáveis do PDF/W3C).
    // A saturação sem ordenar canais: (c - mín) * sat / (máx - mín) leva o máx a sat e o mín a 0.
    static inline Rgb WithSatAndLuma(Color32 hue, float sat, float target) noexcept {
        const float sr = hue.r;
        const float sg = hue.g;
        const float sb = hue.b;
        const float src_min = std::min(sr, std::min(sg, sb));
        const float span = std::max(sr, std::max(sg, sb)) - src_min;
        auto set_sat = [&](float c) { return span > 0.0f ? ((c - src_min) * sat) / span : 0.0f; };
        float r = set_sat(sr);
        float g = set_sat(sg);
        float b = set_sat(sb);

        const float delta = target - Luma(r, g, b);
        r = r + delta;
        g = g + delta;
        b = b + delta;

        const float lum = Luma(r, g, b);
        const float low = std::min(r, std::min(g, b));
        const float high = std::max(r, std::max(g, b));
        if (low < 0.0f) {
            r = lum + ((r - lum) * lum) / (lum - low);
            g = lum + ((g - lum) * lum) / (lum - low);
            b = lum + ((b - lum) * lum) / (lum - low);
        }
        if (high > 255.0f) {
            r = lum + ((r - lum) * (255.0f - lum)) / (high - lum);
            g = lum + ((g - lum) * (255.0f - lum)) / (high - lum);
            b = lum + ((b - lum) * (255.0f - lum)) / (high - lum);
        }
        return {r, g, b};
    }

    static inline uint8_t RoundToChannel(float c) noexcept {
        return static_cast<uint8_t>(std::clamp(c + 0.5f, 0.0f, 255.0f));
    }

    static inline Color32 Rounded(Rgb c) noexcept {
        return Color32(RoundToChannel(c.r), RoundToChannel(c.g), RoundToChannel(c.b), 255);
    }

    // Nos modos de cor abaixo a mistura só vale onde o destino cobre: a cor nova da origem vai da dela
    // mesma (destino vazio) à misturada (destino opaco), e o Normal faz o resto. `mixed` já vem em inteiros:
    // com o destino opaco ela sai intacta.
    static inline Color32 WhereCovered(Color32 src, Color32 mixed, Color32 dst) noexcept {
        const float da = static_cast<float>(dst.a) * kInv255;
        auto channel = [da](uint8_t s, uint8_t m) {
            const float from = s;
            return RoundToChannel(from + (static_cast<float>(m) - from) * da);
        };
        return Color32(channel(src.r, mixed.r), channel(src.g, mixed.g), channel(src.b, mixed.b), src.a);
    }

    // Matiz: a matiz da origem com a saturação e a luminância do destino.
    static inline Color32 HueSource(Color32 src, Color32 dst) noexcept {
        return WhereCovered(src, Rounded(WithSatAndLuma(src, Saturation(dst), Luma(dst.r, dst.g, dst.b))), dst);
    }

    // Cor: a matiz e a saturação da origem com a luminância do destino.
    static inline Color32 ColorSource(Color32 src, Color32 dst) noexcept {
        return WhereCovered(src, Rounded(WithSatAndLuma(src, Saturation(src), Luma(dst.r, dst.g, dst.b))), dst);
    }

    static inline Color32 SaturationSource(Color32 src, Color32 dst) noexcept {
        return WhereCovered(src, Rounded(WithSatAndLuma(dst, Saturation(src), Luma(dst.r, dst.g, dst.b))), dst);
    }

    static inline Color32 LuminanceSource(Color32 src, Color32 dst) noexcept {
        return WhereCovered(src, Rounded(WithSatAndLuma(dst, Saturation(dst), Luma(src.r, src.g, src.b))), dst);
    }

    static inline Color32 DarkerColorSource(Color32 src, Color32 dst) noexcept {
        const bool keeps_src = Luma(src.r, src.g, src.b) < Luma(dst.r, dst.g, dst.b);
        return WhereCovered(src, keeps_src ? src : dst, dst);
    }

    static inline Color32 LighterColorSource(Color32 src, Color32 dst) noexcept {
        const bool keeps_src = Luma(src.r, src.g, src.b) > Luma(dst.r, dst.g, dst.b);
        return WhereCovered(src, keeps_src ? src : dst, dst);
    }

    // Exclusão: d + s - 2ds. A soma dos dois produtos nunca passa de 255 * 255.
    static inline int MixExclusion(int d, int s) noexcept { return (d * (255 - s) + s * (255 - d)) / 255; }

    // Luz brilhante: superexposição com o dobro da metade escura, subexposição com o dobro da clara.
    static inline int MixVividLight(int d, int s) noexcept {
        if (s < 128) {
            return s == 0 ? (d == 255 ? 255 : 0) : std::max(255 - ((255 - d) * 255) / (2 * s), 0);
        }
        const int room = 2 * (255 - s);
        return room == 0 ? (d == 0 ? 0 : 255) : std::min((d * 255) / room, 255);
    }

    // Luz do pino: escurecer com o dobro da metade escura, clarear com o dobro da clara.
    static inline int MixPinLight(int d, int s) noexcept { return std::max(2 * s - 255, std::min(d, 2 * s)); }

    static inline int MixHardMix(int d, int s) noexcept { return d + s > 255 ? 255 : 0; }

    static inline int MixSubtract(int d, int s) noexcept { return std::max(d - s, 0); }

    static inline int MixDivide(int d, int s) noexcept {
        return s == 0 ? (d == 0 ? 0 : 255) : std::min((d * 255) / s, 255);
    }
};

} // namespace Draw
