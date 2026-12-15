// BrushTileStamper — pintar na máscara de camada (F25) pelo valor da cor, como no Photoshop: preto
// esconde, branco revela e cinza deixa meio à mostra. A máscara guarda no alfa QUANTO ESCONDE; o
// carimbo leva esse alfa em direção ao alvo da cor, na proporção da cobertura do pincel.
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include "../core/effects/blend_modes.hpp"

namespace Draw {

double MaskHideForColor(Color32 color) noexcept {
    const double luma = static_cast<double>(BlendMath::kLumaRed) * color.r +
                        static_cast<double>(BlendMath::kLumaGreen) * color.g +
                        static_cast<double>(BlendMath::kLumaBlue) * color.b;
    return std::clamp(kChannelMax - luma, kMaskHideNothing, kChannelMax);
}

bool PaintsMaskValue(const DabContext& ctx) noexcept {
    if (ctx.mask_hide_target < kMaskHideNothing) return false;
    const BrushPaintMode mode = ctx.params->mode;
    // Borracha (revela), dedo e desfoque agem sobre o que já está na máscara, como antes.
    return mode != BrushPaintMode::Eraser && mode != BrushPaintMode::Smudge && mode != BrushPaintMode::Blur;
}

namespace {

bool ApplyMaskValuePixel(const DabContext& ctx, Color32& dst, int32_t x, int32_t y, double coverage) noexcept {
    const double amount = ctx.dab_alpha * coverage;
    const double moved = static_cast<double>(dst.a) + (ctx.mask_hide_target - static_cast<double>(dst.a)) * amount;
    const uint8_t hide = QuantizeChannel(moved, DabDitherUnit(x, y, ctx.dab_index));
    if (hide == dst.a) {
        return false;
    }
    // Só o alfa conta na máscara; pixel que não esconde nada volta a ser vazio (ladrilho podável).
    dst = (hide == 0) ? Color32::Transparent() : Color32(0, 0, 0, hide);
    return true;
}

} // namespace

bool BrushTileStamper::StampTile_MaskValue(const DabContext& ctx, TileWorkItem& work) {
    Color32* tile_data = work.tile->Data();
    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);

    for (int32_t y = work.start_y; y <= work.end_y; ++y) {
        const double dy = (static_cast<double>(y) + kHalfUnit) - ctx.pos.y;
        const double dy2 = dy * dy;
        int32_t rx_start = work.start_x;
        int32_t rx_end = work.end_x;
        if (!ComputeCircleRowSpan(ctx, work, dy2, rx_start, rx_end)) {
            continue;
        }

        const size_t row_offset = static_cast<size_t>(y - work.tile_top) * Tile::SIZE;
        for (int32_t x = rx_start; x <= rx_end; ++x) {
            if (has_selection && !ctx.selection->IsSelected(x, y)) {
                continue;
            }
            const double dx = (static_cast<double>(x) + kHalfUnit) - ctx.pos.x;
            double coverage = kCoverageFull;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, coverage)) {
                continue;
            }
            if (ApplyMaskValuePixel(ctx, tile_data[row_offset + (x - work.tile_left)], x, y, coverage)) {
                modified = true;
            }
        }
    }

    if (modified) {
        work.tile->MarkDirty();
    }
    return modified;
}

} // namespace Draw
