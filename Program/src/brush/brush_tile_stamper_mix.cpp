#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"

// Caneta, aerógrafo, pincel, aquarela e marcador com mistura perceptual/pigmento. A cobertura e o
// alfa são os mesmos do caminho Normal; só a interpolação da cor muda de espaço.

namespace Draw {

namespace {

constexpr float kNoCachedWeight = -1.0f;

// Áreas chapadas repetem (cor de baixo, peso): guarda o último resultado para não decodificar.
class InkMixer {
public:
    InkMixer(ColorMixMode mode, Color32 ink) noexcept
        : memo_(ThreadEncodeMemo(mode)), ink_(EncodeMix(mode, ink)) {}

    const std::array<double, 3>& Mix(Color32 under, float t) noexcept {
        if (t != weight_ || under.r != under_.r || under.g != under_.g || under.b != under_.b) {
            weight_ = t;
            under_ = under;
            MixVector mixed = memo_.Get(under);
            for (int i = 0; i < kMixBands; ++i) {
                mixed[i] += (ink_[i] - mixed[i]) * t;
            }
            DecodeMix(memo_.mode, mixed, rgb_);
        }
        return rgb_;
    }

private:
    EncodeMemo& memo_;
    MixVector ink_;
    std::array<double, 3> rgb_{};
    Color32 under_{0, 0, 0, 0};
    float weight_ = kNoCachedWeight;
};

bool ApplyInkPixel(const DabContext& ctx, InkMixer& mixer, Color32 ink, double coverage, int32_t x,
                   int32_t y, Color32& dst) noexcept {
    const bool marker = ctx.params->mode == BrushPaintMode::Marker;
    const double src_a = marker ? coverage * kMarkerAlphaScale : coverage;
    const double dither_u = DabDitherUnit(x, y, ctx.dab_index);
    const Color32 old_dst = dst;

    if (dst.a == 0) {
        if (!ctx.lock_alpha) {
            dst = ink;
            dst.a = QuantizeChannel(src_a * kChannelMax, dither_u);
        }
        return dst != old_dst;
    }

    double t = src_a;
    double out_a = dst.a * kInvChannelMax;
    if (!ctx.lock_alpha && marker) {
        // Marcador: o alfa sobe até a densidade do pincel, sem nunca passar dela.
        const double max_a = ctx.params->density;
        if (out_a < max_a) {
            out_a += src_a * (max_a - out_a);
        }
    } else if (!ctx.lock_alpha) {
        out_a = src_a + out_a * (1.0 - src_a);
        if (out_a <= kMinComposeAlpha) {
            return false;
        }
        t = src_a / out_a;
    }

    const std::array<double, 3>& rgb = mixer.Mix(dst, static_cast<float>(t));
    dst.r = QuantizeChannel(rgb[0], dither_u);
    dst.g = QuantizeChannel(rgb[1], dither_u);
    dst.b = QuantizeChannel(rgb[2], dither_u);
    if (!ctx.lock_alpha) {
        dst.a = QuantizeChannel(out_a * kChannelMax, dither_u);
    }
    return dst != old_dst;
}

} // namespace

bool BrushTileStamper::StampTile_ColorMix(const DabContext& ctx, TileWorkItem& work) {
    const Color32 ink = (ctx.params->mode == BrushPaintMode::Marker)
        ? ctx.active_color
        : Color32(RoundChannel(ctx.ink_r), RoundChannel(ctx.ink_g), RoundChannel(ctx.ink_b), ctx.active_color.a);

    Color32* tile_data = work.tile->Data();
    bool modified = false;
    const bool has_selection = ctx.selection->HasSelection();
    const bool is_custom_tip = (ctx.params->custom_tip != nullptr);
    InkMixer mixer(ctx.params->mix_mode, ink);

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
            double falloff = kCoverageFull;
            if (!EvaluateDabPixelFalloff(ctx, work.fully_inside, is_custom_tip, x, y, dx, dy, dy2, falloff)) {
                continue;
            }
            const double coverage = ctx.dab_alpha * falloff;
            if (coverage <= kMinSignificantAlpha) {
                continue;
            }
            Color32& dst = tile_data[row_offset + (x - work.tile_left)];
            if (ApplyInkPixel(ctx, mixer, ink, coverage, x, y, dst)) {
                modified = true;
            }
        }
    }
    return modified;
}

std::vector<std::pair<int32_t, int32_t>> BrushTileStamper::StampMixBatch(
    const DabContext& ctx, std::vector<TileWorkItem>& work_list, bool ink_mix) {
    // Faixas de kMixStampRowChunk linhas de cada tile; `owner` liga a faixa ao tile do lote.
    std::vector<TileWorkItem> bands;
    std::vector<size_t> owner;
    int64_t pixels = 0;
    for (size_t i = 0; i < work_list.size(); ++i) {
        const TileWorkItem& work = work_list[i];
        pixels += static_cast<int64_t>(work.end_y - work.start_y + 1) * (work.end_x - work.start_x + 1);
        for (int32_t y = work.start_y; y <= work.end_y; y += kMixStampRowChunk) {
            TileWorkItem band = work;
            band.start_y = y;
            band.end_y = std::min(y + kMixStampRowChunk - 1, work.end_y);
            bands.push_back(band);
            owner.push_back(i);
        }
    }

    const int threads = MixStampThreads(pixels);
    const int band_count = static_cast<int>(bands.size());
    std::vector<uint8_t> band_modified(bands.size(), 0);
#if defined(_OPENMP)
    #pragma omp parallel for schedule(dynamic, 1) num_threads(threads) if(threads > 1)
#endif
    for (int b = 0; b < band_count; ++b) {
        TileWorkItem& band = bands[static_cast<size_t>(b)];
        const bool modified = ink_mix ? StampTile_ColorMix(ctx, band) : StampTile_SmudgeMix(ctx, band);
        band_modified[static_cast<size_t>(b)] = modified ? 1 : 0;
    }

    // Marca cada tile uma vez (como o carimbo por tile fazia), na ordem do lote.
    std::vector<uint8_t> tile_modified(work_list.size(), 0);
    for (size_t b = 0; b < bands.size(); ++b) {
        tile_modified[owner[b]] |= band_modified[b];
    }
    std::vector<std::pair<int32_t, int32_t>> modified_tiles;
    for (size_t i = 0; i < work_list.size(); ++i) {
        if (tile_modified[i]) {
            work_list[i].tile->MarkDirty();
            modified_tiles.push_back({work_list[i].tx, work_list[i].ty});
        }
    }
    return modified_tiles;
}

} // namespace Draw
