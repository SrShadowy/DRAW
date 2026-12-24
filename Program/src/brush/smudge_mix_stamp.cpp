#include "smudge_mix.hpp"
#include "smudge_mix_simd.hpp"
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include <algorithm>
#include <array>

// Carimbo do patch de mistura (dedo perceptual/pigmento e pincel que carrega tinta). Separado de
// smudge_mix.cpp, que fica com a absorção do patch.

namespace Draw {

namespace {

// QuantizeChannel dos três canais com o mesmo dither.
Color32 QuantizeRgb(const MixRgb& rgb, uint8_t alpha, double dither_u) noexcept {
#if defined(DRAW_MIX_INK_SSE2)
    const __m128d dither = _mm_set1_pd(dither_u);
    const auto quantize = [dither](__m128d value) {   // dois canais nos 64 bits de baixo
        const __m128d clamped = _mm_min_pd(_mm_max_pd(value, _mm_setzero_pd()), _mm_set1_pd(kChannelMax));
        const __m128i nearest = _mm_cvttpd_epi32(_mm_add_pd(clamped, _mm_set1_pd(kHalfUnit)));
        const __m128d apart = _mm_andnot_pd(_mm_set1_pd(-0.0), _mm_sub_pd(clamped, _mm_cvtepi32_pd(nearest)));
        const __m128i exact64 = _mm_castpd_si128(_mm_cmplt_pd(apart, _mm_set1_pd(kQuantizeExactEpsilon)));
        const __m128i exact = _mm_shuffle_epi32(exact64, _MM_SHUFFLE(3, 3, 2, 0));
        const __m128i dithered = _mm_cvttpd_epi32(_mm_add_pd(clamped, dither));
        return _mm_or_si128(_mm_and_si128(exact, nearest), _mm_andnot_si128(exact, dithered));
    };
    const __m128 all = _mm_load_ps(rgb.data());
    const __m128i rg = quantize(_mm_cvtps_pd(all));
    const __m128i b = quantize(_mm_cvtps_pd(_mm_movehl_ps(all, all)));
    const __m128i words = _mm_packs_epi32(_mm_unpacklo_epi64(rg, b), _mm_setzero_si128());
    const uint32_t bytes = static_cast<uint32_t>(_mm_cvtsi128_si32(_mm_packus_epi16(words, words)));   // satura em 255
    return Color32(static_cast<uint8_t>(bytes), static_cast<uint8_t>(bytes >> 8), static_cast<uint8_t>(bytes >> 16),
                   alpha);
#else
    return Color32(QuantizeChannel(rgb[0], dither_u), QuantizeChannel(rgb[1], dither_u),
                   QuantizeChannel(rgb[2], dither_u), alpha);
#endif
}

// Deposita a tinta do patch em `dst` com taxa `rate`, incluindo alfa (mesma regra do dedo normal),
// interpolando a cor no espaço de mistura.
bool ApplyMixPixel(const DabContext& ctx, float rate, const MixInk& ink,
                   const EncodedUnder* cached, EncodeMemo& memo, double dither_u, Color32& dst) noexcept {
    if (ctx.lock_alpha && (dst.a == 0 || ink.a <= 0.0f)) {
        return false;
    }
    if (ink.a <= 0.0f) {
        if (dst.a == 0) {
            return false;
        }
        const float dst_weight = static_cast<float>(dst.a * kInvChannelMax) * (1.0f - rate);
        const uint8_t out_a = QuantizeChannel(static_cast<double>(dst_weight) * kChannelMax, dither_u);
        if (out_a == 0) {
            dst = Color32::Transparent();
            return true;
        }
        const bool changed = (dst.a != out_a);
        dst.a = out_a;
        return changed;
    }

    const float da = static_cast<float>(dst.a * kInvChannelMax);
    const float ink_weight = ink.a * rate;
    const float dst_weight = ctx.lock_alpha ? 1.0f - ink_weight : da * (1.0f - rate);
    const float total = dst_weight + ink_weight;
    const Color32 old_dst = dst;

    const uint8_t out_a =
        ctx.lock_alpha ? dst.a : QuantizeChannel(static_cast<double>(total) * kChannelMax, dither_u);
    if (out_a == 0 || total <= 0.0f) {
        dst = Color32::Transparent();
        return dst != old_dst;
    }

    MixVector mixed{};
    const float inv_total = 1.0f / total;
    const float ink_scale = (ctx.lock_alpha ? rate : ink_weight / std::max(ink.a, 1e-6f)) * inv_total;
    if (dst_weight <= 0.0f) {
        for (int i = 0; i < kMixBands; ++i) {
            mixed[i] = ink.c[i] * ink_scale;
        }
    } else {
        const bool hit = (cached != nullptr && cached->color == dst);
        const MixVector& under = hit ? cached->value : memo.Get(dst);
        const float dst_scale = dst_weight * inv_total;
        for (int i = 0; i < kMixBands; ++i) {
            mixed[i] = under[i] * dst_scale + ink.c[i] * ink_scale;
        }
    }
    MixRgb rgb;
    DecodeMix(memo.mode, mixed, rgb);
    dst = QuantizeRgb(rgb, out_a, dither_u);
    return dst != old_dst;
}

} // namespace

bool BrushTileStamper::StampTile_SmudgeMix(const DabContext& ctx, TileWorkItem& work) {
    const SmudgeMixPatch* patch = ctx.smudge_mix;
    if (!patch || !patch->IsReady()) {
        return false;
    }
    const int32_t y_begin = std::max(work.start_y, patch->Y0());
    const int32_t y_end = std::min(work.end_y, patch->Y0() + patch->Size() - 1);

    Color32* tile_data = work.tile->Data();
    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);
    const bool coarse = patch->Step() > 1;
    EncodeMemo& memo = ThreadEncodeMemo(patch->Mode());
    const MixInk* const cells = patch->Cells();
    std::array<BilinearTap, Tile::SIZE> columns;
    if (coarse) {
        const int32_t last = std::min(work.end_x, patch->X0() + patch->Size() - 1);
        for (int32_t x = std::max(work.start_x, patch->X0()); x <= last; ++x) {
            columns[static_cast<size_t>(x - work.tile_left)] = patch->SampleColumn(x);
        }
    }

    for (int32_t y = y_begin; y <= y_end; ++y) {
        const double dy = (static_cast<double>(y) + kHalfUnit) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }
        rx_start = std::max(rx_start, patch->X0());
        rx_end = std::min(rx_end, patch->X0() + patch->Size() - 1);

        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        const uint32_t row_seed = DitherRowSeed(y, ctx.dab_index);
        const BilinearRow brow = coarse ? patch->SampleRow(y) : BilinearRow{};
        const EncodedUnder* cache_row = patch->EncodedRow(y);
        int32_t cache_col = patch->WrapCoord(rx_start);
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            const EncodedUnder* cached = cache_row ? cache_row + cache_col : nullptr;
            cache_col = (cache_col + 1 == patch->Size()) ? 0 : cache_col + 1;
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + kHalfUnit) - ctx.pos.x;
            double falloff = 1.0;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }
            const double rate = ctx.dab_alpha * falloff;
            if (rate <= kMinSignificantAlpha) {
                continue;
            }
            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            if (ctx.lock_alpha && dst.a == 0) {
                continue;
            }
            MixInk ink;
            if (coarse) {
                BilinearTap tap = columns[static_cast<size_t>(x - work.tile_left)];
                tap.ty = brow.ty;
                ink = BilerpInk(tap, cells[brow.row0_offset + tap.i00], cells[brow.row0_offset + tap.i01],
                                cells[brow.row1_offset + tap.i10], cells[brow.row1_offset + tap.i11]);
            } else {
                ink = patch->At(x, y);
            }
            const double dither_u = DabDitherUnitWithRowSeed(x, row_seed);
            if (ApplyMixPixel(ctx, static_cast<float>(rate), ink, cached, memo, dither_u, dst)) {
                modified = true;
            }
        }
    }
    return modified;
}

} // namespace Draw
