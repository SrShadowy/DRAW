#pragma once

#include "../base/types.hpp"
#include "../layers/layer.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

class BlendMath {
public:
    static constexpr float kZeroF = 0.0f;
    static constexpr float kUnitF = 1.0f;
    static constexpr float kInv255 = kUnitF / 255.0f;
    // Pesos de luminância (BT.601) dos modos Cor e Limiar 1-bit.
    static constexpr float kLumaRed = 0.299f;
    static constexpr float kLumaGreen = 0.587f;
    static constexpr float kLumaBlue = 0.114f;
    // Limiar 1-bit: abaixo deste alfa o pixel não entra; abaixo desta luminância vira preto.
    static constexpr uint8_t kBinaryMinAlpha = 128;
    static constexpr float kBinaryLumaThreshold = 128.0f;

    static inline Color32 BlendNormal(Color32 dst, Color32 src, float opacity) noexcept {
        if (src.a == 0 || opacity <= kZeroF) {
            return dst;
        }
        if (dst.a == 0 && opacity >= kUnitF) {
            return src;
        }
        const float sa = (static_cast<float>(src.a) * kInv255) * opacity;
        if (sa <= 0.0f) {
            return dst;
        }

        if (dst.a == 0) {
            const uint8_t out_a = static_cast<uint8_t>(std::clamp(sa * 255.0f + 0.5f, 0.0f, 255.0f));
            return Color32(src.r, src.g, src.b, out_a);
        }

        const float inv_sa = 1.0f - sa;
        if (dst.a == 255) {
            const uint8_t r = static_cast<uint8_t>(std::clamp(src.r * sa + dst.r * inv_sa + 0.5f, 0.0f, 255.0f));
            const uint8_t g = static_cast<uint8_t>(std::clamp(src.g * sa + dst.g * inv_sa + 0.5f, 0.0f, 255.0f));
            const uint8_t b = static_cast<uint8_t>(std::clamp(src.b * sa + dst.b * inv_sa + 0.5f, 0.0f, 255.0f));
            return Color32(r, g, b, 255);
        }

        const float da = static_cast<float>(dst.a) * kInv255;
        const float da_inv_sa = da * inv_sa;
        const float out_a = sa + da_inv_sa;
        if (out_a <= 0.0f) {
            return Color32::Transparent();
        }

        const float inv_out_a = kUnitF / out_a;
        const uint8_t r = static_cast<uint8_t>(std::clamp((src.r * sa + dst.r * da_inv_sa) * inv_out_a + 0.5f, 0.0f, 255.0f));
        const uint8_t g = static_cast<uint8_t>(std::clamp((src.g * sa + dst.g * da_inv_sa) * inv_out_a + 0.5f, 0.0f, 255.0f));
        const uint8_t b = static_cast<uint8_t>(std::clamp((src.b * sa + dst.b * da_inv_sa) * inv_out_a + 0.5f, 0.0f, 255.0f));
        const uint8_t a = static_cast<uint8_t>(std::clamp(out_a * 255.0f + 0.5f, 0.0f, 255.0f));

        return Color32(r, g, b, a);
    }

    // Composição Canônica com Alfa (Padrão W3C / Krita / SVG Compositing Level 1)
    template <typename BlendFn>
    static inline Color32 CompositeWithAlpha(Color32 dst, Color32 src, float opacity, BlendFn&& blend_fn) noexcept {
        const float sa = (static_cast<float>(src.a) * kInv255) * opacity;
        if (sa <= 0.0f) {
            return dst;
        }

        const float da = static_cast<float>(dst.a) * kInv255;
        if (da <= 0.0f) {
            const uint8_t out_a = static_cast<uint8_t>(std::clamp(sa * 255.0f + 0.5f, 0.0f, 255.0f));
            return Color32(src.r, src.g, src.b, out_a);
        }

        const float out_a = sa + da * (1.0f - sa);
        if (out_a <= 0.0f) {
            return Color32::Transparent();
        }

        const float inv_out_a = kUnitF / out_a;
        const float w_empty = sa * (1.0f - da);
        const float w_blend = sa * da;
        const float w_dst   = da * (1.0f - sa);

        auto blend_ch = [&](uint8_t d, uint8_t s) -> uint8_t {
            const float b_val = static_cast<float>(blend_fn(d, s));
            const float c = (w_empty * static_cast<float>(s) +
                             w_blend * b_val +
                             w_dst   * static_cast<float>(d)) * inv_out_a;
            return static_cast<uint8_t>(std::clamp(c + 0.5f, 0.0f, 255.0f));
        };

        const uint8_t r = blend_ch(dst.r, src.r);
        const uint8_t g = blend_ch(dst.g, src.g);
        const uint8_t b = blend_ch(dst.b, src.b);
        const uint8_t a = static_cast<uint8_t>(std::clamp(out_a * 255.0f + 0.5f, 0.0f, 255.0f));

        return Color32(r, g, b, a);
    }

    // Como CompositeWithAlpha, mas a cobertura da origem (sa = alfa * opacidade) entra na conta do
    // modo antes do corte em 0..255: `faded(d, s, sa)` já devolve o canal final onde os dois cobrem.
    // É o que o SAI faz (e o Photoshop com a opacidade de preenchimento) nos modos de luz: meia
    // opacidade é metade do efeito, não metade do caminho até o resultado já cortado.
    template<typename FadedFn>
    static inline Color32 CompositeFadeThenClamp(Color32 dst, Color32 src, float opacity, FadedFn&& faded) noexcept {
        const float sa = (static_cast<float>(src.a) * kInv255) * opacity;
        if (sa <= 0.0f) {
            return dst;
        }

        const float da = static_cast<float>(dst.a) * kInv255;
        if (da <= 0.0f) {
            const uint8_t out_a = static_cast<uint8_t>(std::clamp(sa * 255.0f + 0.5f, 0.0f, 255.0f));
            return Color32(src.r, src.g, src.b, out_a);
        }

        const float out_a = sa + da * (1.0f - sa);
        const float inv_out_a = kUnitF / out_a;
        const float w_empty = sa * (1.0f - da);

        auto blend_ch = [&](uint8_t d, uint8_t s) -> uint8_t {
            const float g = faded(static_cast<float>(d), static_cast<float>(s), sa);
            const float c = (w_empty * static_cast<float>(s) + da * g) * inv_out_a;
            return static_cast<uint8_t>(std::clamp(c + 0.5f, 0.0f, 255.0f));
        };

        const uint8_t r = blend_ch(dst.r, src.r);
        const uint8_t g = blend_ch(dst.g, src.g);
        const uint8_t b = blend_ch(dst.b, src.b);
        const uint8_t a = static_cast<uint8_t>(std::clamp(out_a * 255.0f + 0.5f, 0.0f, 255.0f));

        return Color32(r, g, b, a);
    }

    // Subexposição com a cobertura antes do corte: d / (1 - s * sa).
    static inline float FadedColorDodge(float d, float s, float sa) noexcept {
        const float faded_s = s * sa;
        if (faded_s >= 255.0f) {
            return 255.0f;
        }
        return std::min((d * 255.0f) / (255.0f - faded_s), 255.0f);
    }

    // Adição (o Brilho/Shine do SAI, a Subexposição linear do Photoshop): d + sa * s.
    static inline float FadedAdd(float d, float s, float sa) noexcept {
        return std::min(d + sa * s, 255.0f);
    }

    // Queimar linear (a Sombra/Shade do SAI): d + sa * (s - 255). Branco não muda nada.
    static inline float FadedLinearBurn(float d, float s, float sa) noexcept {
        return std::clamp(d + sa * (s - 255.0f), 0.0f, 255.0f);
    }

    // Luz linear com a cobertura antes do corte: d + sa * (2s - 255).
    static inline float FadedLinearLight(float d, float s, float sa) noexcept {
        return std::clamp(d + sa * (s + s - 255.0f), 0.0f, 255.0f);
    }

    static inline Color32 BlendMultiply(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            return (d * s) / 255;
        });
    }

    static inline Color32 BlendScreen(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            return 255 - ((255 - d) * (255 - s)) / 255;
        });
    }

    static inline Color32 BlendOverlay(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            if (d < 128) {
                return (2 * d * s) / 255;
            }
            return 255 - (2 * (255 - d) * (255 - s)) / 255;
        });
    }

    static inline Color32 BlendHardLight(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            if (s < 128) {
                return (2 * d * s) / 255;
            }
            return 255 - (2 * (255 - d) * (255 - s)) / 255;
        });
    }

    static inline Color32 BlendSoftLight(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            float df = d / 255.0f;
            float sf = s / 255.0f;
            float r;
            if (sf <= 0.5f) {
                r = df - (1.0f - 2.0f * sf) * df * (1.0f - df);
            } else {
                float d_sqrt = std::sqrt(df);
                r = df + (2.0f * sf - 1.0f) * (d_sqrt - df);
            }
            return static_cast<int>(std::clamp(r * 255.0f + 0.5f, 0.0f, 255.0f));
        });
    }

    static inline Color32 BlendLuminosity(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeFadeThenClamp(dst, src, opacity, FadedAdd);
    }

    static inline Color32 BlendShade(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeFadeThenClamp(dst, src, opacity, FadedLinearBurn);
    }

    static inline Color32 BlendDarken(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            return std::min(d, s);
        });
    }

    static inline Color32 BlendLighten(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            return std::max(d, s);
        });
    }

    static inline Color32 BlendColorDodge(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeFadeThenClamp(dst, src, opacity, FadedColorDodge);
    }

    static inline Color32 BlendColorBurn(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            if (s == 0) {
                return 0;
            }
            int val = 255 - ((255 - d) * 255) / s;
            return std::clamp(val, 0, 255);
        });
    }

    static inline Color32 BlendDifference(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeWithAlpha(dst, src, opacity, [](uint8_t d, uint8_t s) {
            return std::abs(static_cast<int>(d) - static_cast<int>(s));
        });
    }

    // Luz linear: d + 2s - 255. Cinza médio não muda nada; mais claro clareia, mais escuro escurece.
    static inline Color32 BlendLinearLight(Color32 dst, Color32 src, float opacity) noexcept {
        return CompositeFadeThenClamp(dst, src, opacity, FadedLinearLight);
    }

    // kLumaRed * r + kLumaGreen * g + kLumaBlue * b, nesta ordem (a versão SSE2 repete a ordem).
    static inline float Luma(float r, float g, float b) noexcept {
        return kLumaRed * r + kLumaGreen * g + kLumaBlue * b;
    }

    // Matiz, a cor nova da origem (a mistura depois é a do Normal): a matiz da origem com a
    // saturação (máx - mín) e a luminância do destino; o que passar de 0..255 volta para dentro
    // mantendo a luminância (SetSat, SetLum e ClipColor dos modos não separáveis do PDF/W3C).
    // A saturação sem ordenar canais: (c - mín) * sat / (máx - mín) leva o máx a sat e o mín a 0.
    // Destino vazio = a origem como está.
    static inline Color32 HueSource(Color32 src, Color32 dst) noexcept {
        if (dst.a == 0) {
            return src;
        }
        const float dr = dst.r;
        const float dg = dst.g;
        const float db = dst.b;
        const float sat = std::max(dr, std::max(dg, db)) - std::min(dr, std::min(dg, db));
        const float sr = src.r;
        const float sg = src.g;
        const float sb = src.b;
        const float src_min = std::min(sr, std::min(sg, sb));
        const float span = std::max(sr, std::max(sg, sb)) - src_min;
        auto set_sat = [&](float c) { return span > 0.0f ? ((c - src_min) * sat) / span : 0.0f; };
        float r = set_sat(sr);
        float g = set_sat(sg);
        float b = set_sat(sb);

        const float delta = Luma(dr, dg, db) - Luma(r, g, b);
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
        auto to_channel = [](float c) {
            return static_cast<uint8_t>(std::clamp(c + 0.5f, 0.0f, 255.0f));
        };
        return Color32(to_channel(r), to_channel(g), to_channel(b), src.a);
    }

    static inline Color32 BlendHue(Color32 dst, Color32 src, float opacity) noexcept {
        return BlendNormal(dst, HueSource(src, dst), opacity);
    }

    // Blend Color (Transferência de cromaticidade preservando luminância do fundo)
    static inline Color32 BlendColor(Color32 dst, Color32 src, float opacity) noexcept {
        float da = static_cast<float>(dst.a) / 255.0f;
        if (da <= 0.0f) {
            return BlendNormal(dst, src, opacity);
        }
        float lum_dst = kLumaRed * dst.r + kLumaGreen * dst.g + kLumaBlue * dst.b;
        float lum_src = kLumaRed * src.r + kLumaGreen * src.g + kLumaBlue * src.b;
        float delta = lum_dst - lum_src;

        uint8_t cr = static_cast<uint8_t>(std::clamp(src.r + delta, 0.0f, 255.0f));
        uint8_t cg = static_cast<uint8_t>(std::clamp(src.g + delta, 0.0f, 255.0f));
        uint8_t cb = static_cast<uint8_t>(std::clamp(src.b + delta, 0.0f, 255.0f));

        return BlendNormal(dst, Color32(cr, cg, cb, src.a), opacity);
    }

    static inline Color32 Blend(Color32 dst, Color32 src, BlendMode mode, float opacity) noexcept {
        switch (mode) {
            case BlendMode::Multiply:        return BlendMultiply(dst, src, opacity);
            case BlendMode::Screen:          return BlendScreen(dst, src, opacity);
            case BlendMode::Overlay:         return BlendOverlay(dst, src, opacity);
            case BlendMode::HardLight:       return BlendHardLight(dst, src, opacity);
            case BlendMode::SoftLight:       return BlendSoftLight(dst, src, opacity);
            case BlendMode::Luminosity:      return BlendLuminosity(dst, src, opacity);
            case BlendMode::Shade:           return BlendShade(dst, src, opacity);
            case BlendMode::Darken:          return BlendDarken(dst, src, opacity);
            case BlendMode::Lighten:         return BlendLighten(dst, src, opacity);
            case BlendMode::ColorDodge:      return BlendColorDodge(dst, src, opacity);
            case BlendMode::ColorBurn:       return BlendColorBurn(dst, src, opacity);
            case BlendMode::Difference:      return BlendDifference(dst, src, opacity);
            case BlendMode::LinearLight:     return BlendLinearLight(dst, src, opacity);
            case BlendMode::Hue:             return BlendHue(dst, src, opacity);
            case BlendMode::Color:           return BlendColor(dst, src, opacity);
            case BlendMode::BinaryThreshold: {
                if (src.a < kBinaryMinAlpha) {
                    return dst;
                }
                float lum = kLumaRed * src.r + kLumaGreen * src.g + kLumaBlue * src.b;
                Color32 bin_col = (lum < kBinaryLumaThreshold) ? Color32(0, 0, 0, 255) : Color32(255, 255, 255, 255);
                return BlendNormal(dst, bin_col, opacity);
            }
            case BlendMode::Normal:
            default:                         return BlendNormal(dst, src, opacity);
        }
    }
};

} // namespace Draw
