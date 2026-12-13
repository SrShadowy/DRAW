// BrushTileStamper — mistura da tinta num pixel do modo Cor: a conta de referência (um canal por
// vez), que a versão SSE2 do cabeçalho tem de reproduzir bit a bit.
#include "brush_tile_stamper_color_blend.hpp"

namespace Draw {

bool BlendColorPixelReference(const DabContext& ctx,
                              Color32& dst,
                              double src_a,
                              double dither_u) noexcept {
    const Color32 old_dst = dst;

    if (dst.a == 0) {
        if (!ctx.lock_alpha) {
            dst.r = QuantizeChannel(ctx.ink_r, dither_u);
            dst.g = QuantizeChannel(ctx.ink_g, dither_u);
            dst.b = QuantizeChannel(ctx.ink_b, dither_u);
            dst.a = QuantizeChannel(src_a * kChannelMax, dither_u);
        }
        return dst != old_dst;
    }

    if (ctx.lock_alpha) {
        dst.r = QuantizeChannel(dst.r + (ctx.ink_r - dst.r) * src_a, dither_u);
        dst.g = QuantizeChannel(dst.g + (ctx.ink_g - dst.g) * src_a, dither_u);
        dst.b = QuantizeChannel(dst.b + (ctx.ink_b - dst.b) * src_a, dither_u);
        return dst != old_dst;
    }

    const double da = kAlphaUnit[dst.a];
    const double inv = da * (kOpaqueUnit - src_a);
    const double out_a = src_a + inv;
    if (out_a > kMinComposeAlpha) {
        const double t = src_a / out_a;
        dst.r = QuantizeChannel(dst.r + (ctx.ink_r - dst.r) * t, dither_u);
        dst.g = QuantizeChannel(dst.g + (ctx.ink_g - dst.g) * t, dither_u);
        dst.b = QuantizeChannel(dst.b + (ctx.ink_b - dst.b) * t, dither_u);
        dst.a = QuantizeChannel(out_a * kChannelMax, dither_u);
    }
    return dst != old_dst;
}

bool BlendColorPixelAsCompiled(const DabContext& ctx,
                               Color32& dst,
                               double src_a,
                               double dither_u) noexcept {
    return BlendColorPixel(ctx, dst, src_a, dither_u);
}

} // namespace Draw
