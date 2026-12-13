#pragma once

#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include "brush_tile_stamper_color_blend.hpp"
#include <array>
#include <bit>

namespace Draw {

// Montar a tabela do ConstantAlphaBlender custa 255 divisões: só compensa quando o trecho do
// ladrilho tocado pelo carimbo é grande. Abaixo disso (pincel pequeno, cerdas) vale a conta por pixel.
inline constexpr int64_t kConstantAlphaMinPixels = 16384;   // um quarto de ladrilho

[[nodiscard]] inline bool WorthConstantAlphaBlender(const TileWorkItem& work) noexcept {
    const int64_t width = static_cast<int64_t>(work.end_x) - work.start_x + 1;
    const int64_t height = static_cast<int64_t>(work.end_y) - work.start_y + 1;
    return width * height >= kConstantAlphaMinPixels;
}

// As duas contas de mistura do modo Cor. Dão bytes diferentes, então cada uma continua valendo
// onde sempre valeu.
enum class ConstantAlphaFormula : uint8_t {
    FullTile,   // miolo em ladrilho inteiro: alfa de destino × (1/255)
    Span        // trechos de linha (a conta de BlendColorPixel): alfa de destino / 255, com trava de transparência
};

// Mistura a tinta do carimbo com ALFA FIXO sobre cores de destino variadas. Tinta e alfa são os
// mesmos em todos os pixels, então o resultado só depende da cor que já estava lá e do dither do
// pixel. A conta (destino transparente recebe a tinta pura; senão out_a = src_a + da·(1 − src_a),
// t = src_a / out_a e cada canal anda t em direção à tinta) fica separada em três partes: o que
// depende só do alfa de destino (tabela, montada uma vez), o que depende da cor de destino (tabela
// das cores vistas há pouco, por hash) e o dither (por pixel). Tinta acumulada por carimbos
// anteriores fica pontilhada pelo dither (poucas cores se alternando) e pintura chapada repete a
// mesma cor: nos dois casos a conta por cor sai da tabela. A ordem das operações em ponto flutuante
// é a de sempre: os bytes não mudam (tests/test_large_dab_golden.cpp).
class ConstantAlphaBlender {
public:
    ConstantAlphaBlender(const DabContext& ctx, double src_a, ConstantAlphaFormula formula) noexcept
        : ink_r_(ctx.ink_r), ink_g_(ctx.ink_g), ink_b_(ctx.ink_b), src_a_(src_a),
          lock_alpha_(formula == ConstantAlphaFormula::Span && ctx.lock_alpha) {
        const double inv_src_a = 1.0 - src_a;
        for (int alpha = 1; alpha < kAlphaLevels; ++alpha) {
            AlphaEntry& entry = by_alpha_[static_cast<size_t>(alpha)];
            const double da = (formula == ConstantAlphaFormula::FullTile)
                ? static_cast<double>(alpha) * kInvChannelMax
                : static_cast<double>(alpha) / kChannelMax;
            const double out_a = src_a + da * inv_src_a;
            entry.composes = out_a > kMinComposeAlpha;
            if (entry.composes) {
                entry.t = src_a / out_a;
                entry.alpha = PrepareChannel(out_a * kChannelMax);
            }
        }
        empty_r_ = PrepareChannel(ink_r_);
        empty_g_ = PrepareChannel(ink_g_);
        empty_b_ = PrepareChannel(ink_b_);
        empty_a_ = PrepareChannel(src_a * kChannelMax);
    }

    // Mistura a tinta no pixel `dst` da coluna `x`. true = o pixel mudou.
    [[nodiscard]] bool Blend(Color32& dst, int32_t x, uint32_t row_seed) noexcept {
        const Prepared& blend = Lookup(dst);
        if (!blend.composes) {
            return false;
        }
        Color32 out = blend.exact_color;
        if (!blend.all_exact) {
            const double dither_u = DabDitherUnitWithRowSeed(x, row_seed);
            out.r = QuantizePrepared(blend.r, dither_u);
            out.g = QuantizePrepared(blend.g, dither_u);
            out.b = QuantizePrepared(blend.b, dither_u);
            out.a = QuantizePrepared(blend.a, dither_u);
        }
        if (out == dst) {
            return false;
        }
        dst = out;
        return true;
    }

private:
    static constexpr uint32_t kSlotBits = 8;
    static constexpr uint32_t kSlots = 1u << kSlotBits;
    static constexpr uint32_t kHashMultiplier = 0x9E3779B1u;
    static constexpr uint32_t kKeyBits = 32;

    // O que a mistura calcula a partir do alfa de destino (1 a 255).
    struct AlphaEntry {
        double t = 0;              // src_a / out_a
        PreparedChannel alpha;     // out_a × 255, pronto para quantizar
        bool composes = false;     // out_a acima do mínimo; senão o pixel fica como está
    };

    // Resultado da mistura para UMA cor de destino, antes do dither.
    struct Prepared {
        PreparedChannel r;
        PreparedChannel g;
        PreparedChannel b;
        PreparedChannel a;
        bool composes = true;
        bool all_exact = false;    // nenhum canal depende do dither: a cor final é uma só
        Color32 exact_color;
    };

    [[nodiscard]] static PreparedChannel KeepChannel(uint8_t value) noexcept {
        PreparedChannel kept;
        kept.clamped = static_cast<double>(value);
        kept.exact_value = value;
        kept.exact = true;
        return kept;
    }

    [[nodiscard]] Prepared Prepare(Color32 dst) const noexcept {
        Prepared blend;
        if (dst.a == 0) {
            if (lock_alpha_) {
                blend.composes = false;   // transparência travada: pixel vazio continua vazio
                return blend;
            }
            blend.r = empty_r_;
            blend.g = empty_g_;
            blend.b = empty_b_;
            blend.a = empty_a_;
        } else if (lock_alpha_) {
            blend.r = PrepareChannel(dst.r + (ink_r_ - dst.r) * src_a_);
            blend.g = PrepareChannel(dst.g + (ink_g_ - dst.g) * src_a_);
            blend.b = PrepareChannel(dst.b + (ink_b_ - dst.b) * src_a_);
            blend.a = KeepChannel(dst.a);
        } else {
            const AlphaEntry& entry = by_alpha_[dst.a];
            if (!entry.composes) {
                blend.composes = false;
                return blend;
            }
            blend.r = PrepareChannel(dst.r + (ink_r_ - dst.r) * entry.t);
            blend.g = PrepareChannel(dst.g + (ink_g_ - dst.g) * entry.t);
            blend.b = PrepareChannel(dst.b + (ink_b_ - dst.b) * entry.t);
            blend.a = entry.alpha;
        }
        blend.all_exact = blend.r.exact && blend.g.exact && blend.b.exact && blend.a.exact;
        blend.exact_color = Color32(blend.r.exact_value, blend.g.exact_value, blend.b.exact_value,
                                    blend.a.exact_value);
        return blend;
    }

    // Mapeamento direto pelo hash da cor; colisão só custa recalcular.
    [[nodiscard]] const Prepared& Lookup(Color32 dst) noexcept {
        const uint32_t key = std::bit_cast<uint32_t>(dst);
        const uint32_t slot = (key * kHashMultiplier) >> (kKeyBits - kSlotBits);
        if (!filled_[slot] || keys_[slot] != key) {
            blends_[slot] = Prepare(dst);
            keys_[slot] = key;
            filled_[slot] = 1;
        }
        return blends_[slot];
    }

    double ink_r_;
    double ink_g_;
    double ink_b_;
    double src_a_;
    bool lock_alpha_;
    std::array<AlphaEntry, kAlphaLevels> by_alpha_;
    PreparedChannel empty_r_;
    PreparedChannel empty_g_;
    PreparedChannel empty_b_;
    PreparedChannel empty_a_;
    std::array<uint32_t, kSlots> keys_;
    std::array<uint8_t, kSlots> filled_{};
    std::array<Prepared, kSlots> blends_;
};

} // namespace Draw
