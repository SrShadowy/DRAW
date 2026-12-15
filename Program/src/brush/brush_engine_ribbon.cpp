// Bloco 7 do editor de pincel — Fita (renda, galão, corrente contínua). Autoral: a imagem da ponta é
// dobrada ao longo do traço. Cada passo do traço é um segmento do caminho; cada pixel perto dele pega
// o ponto mais próximo do segmento: o comprimento percorrido até ali é U (a imagem repete a cada
// largura × proporção × ribbon_scale) e a distância com sinal até o centro é V (largura do pincel).
// Determinístico (I8): só depende dos pontos do traço. Desfazer: o tile antigo vai para
// stroke_old_tiles_ antes da primeira escrita, como nos carimbos.
#include "brush_engine.hpp"
#include "brush_dab_variation.hpp"
#include "brush_tile_stamper_math.hpp"
#include "../core/canvas/canvas.hpp"

#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kMaxChannel = 255;
constexpr double kPixelCenter = kHalfUnit;
constexpr double kMinSegmentPx = static_cast<double>(1) / 4;   // passo menor que isto (px) não anda o caminho
constexpr double kMinWidthPx = 1;

// Máscara da ponta em (u, v) ∈ [0,1)×[0,1]: repete em U, prende em V; bilinear. Sem ponta: cheia.
double SampleStrip(const BrushTip* tip, double u, double v) {
    if (!tip || tip->Width() <= 0 || tip->Height() <= 0) {
        return 1;
    }
    const int w = tip->Width();
    const int h = tip->Height();
    const double fx = u * w - kPixelCenter;
    const double fy = std::clamp<double>(v * h - kPixelCenter, 0, h - 1);
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(fy);
    const double ax = fx - x0;
    const double ay = fy - y0;
    const int xa = ((x0 % w) + w) % w;
    const int xb = (xa + 1) % w;
    const int ya = y0;
    const int yb = std::min(y0 + 1, h - 1);
    const std::vector<uint8_t>& m = tip->Mask();
    const auto at = [&](int x, int y) { return static_cast<double>(m[static_cast<size_t>(y) * w + x]); };
    const double top = at(xa, ya) + (at(xb, ya) - at(xa, ya)) * ax;
    const double bottom = at(xa, yb) + (at(xb, yb) - at(xa, yb)) * ax;
    return (top + (bottom - top) * ay) / kMaxChannel;
}

// Pixel de antes do traço composto com a tinta na cobertura `cov` (0..1).
Color32 Compose(Color32 orig, Color32 ink, double cov, bool erase, bool lock_alpha) {
    if (erase) {
        Color32 out = orig;
        out.a = static_cast<uint8_t>(std::lround(orig.a * (1 - cov)));
        return out.a == 0 ? Color32::Transparent() : out;
    }
    const double src_a = cov * ink.a / kMaxChannel;
    const double dst_a = orig.a / static_cast<double>(kMaxChannel);
    if (lock_alpha) {
        if (orig.a == 0) {
            return orig;
        }
        const auto mix = [src_a](uint8_t d, uint8_t s) {
            return static_cast<uint8_t>(std::lround(d + (s - d) * src_a));
        };
        return Color32(mix(orig.r, ink.r), mix(orig.g, ink.g), mix(orig.b, ink.b), orig.a);
    }
    const double out_a = src_a + dst_a * (1 - src_a);
    if (out_a <= 0) {
        return Color32::Transparent();
    }
    const auto channel = [&](uint8_t d, uint8_t s) {
        return static_cast<uint8_t>(std::lround((s * src_a + d * dst_a * (1 - src_a)) / out_a));
    };
    return Color32(channel(orig.r, ink.r), channel(orig.g, ink.g), channel(orig.b, ink.b),
                   static_cast<uint8_t>(std::lround(out_a * kMaxChannel)));
}

struct Segment {
    Vec2 p0;
    Vec2 d;            // p1 − p0
    double len2 = 0;
    double len = 0;
    double w0 = 0;     // largura no início e no fim (pressão)
    double w1 = 0;
    double arc0 = 0;   // comprimento do caminho no início
    // Quanto o segmento cobre ANTES do próprio início (px): só o que a curva com o segmento anterior
    // deixaria de fora no lado de fora da dobra. 0 no 1º segmento (ponta reta no começo do traço).
    double back_px = 0;
};

// Sobra para trás numa junção com giro `turn` (rad): meia largura × tan(giro/2) + 1 px, até a meia largura.
double JointOverlap(double half, double turn) {
    return std::min(half, half * std::abs(std::tan(turn / 2)) + 1);
}

// Cobertura (0..1) da fita no centro de pixel `c`. U = comprimento percorrido até a projeção (sem
// cortar: a textura segue reta pela junção); V = distância perpendicular com sinal. 0 = fora.
double Coverage(const Segment& s, Vec2 c, double repeat_px, const BrushTip* tip) {
    const Vec2 rel = c - s.p0;
    const double along = (rel.x * s.d.x + rel.y * s.d.y) / s.len;   // px ao longo do segmento
    if (along > s.len || along < -s.back_px) {
        return 0;   // fim reto: o próximo segmento continua dali
    }
    const double u_px = s.arc0 + along;
    if (u_px < 0) {
        return 0;
    }
    const double t = std::clamp<double>(along / s.len, 0, 1);
    const double half = (s.w0 + (s.w1 - s.w0) * t) / 2;
    const double perp = (s.d.x * rel.y - s.d.y * rel.x) / s.len;
    const double edge = std::clamp<double>(half - std::abs(perp) + kPixelCenter, 0, 1);
    if (edge <= 0) {
        return 0;
    }
    const double v = std::clamp<double>(kPixelCenter + perp / (2 * half), 0, 1);
    const double u = u_px / repeat_px - std::floor(u_px / repeat_px);
    return edge * SampleStrip(tip, u, v);
}

} // namespace

void BrushEngine::ResetRibbon() noexcept {
    ribbon_has_last_ = false;
    ribbon_first_segment_ = true;
    ribbon_arc_ = 0;
    ribbon_coverage_.clear();
}

void BrushEngine::RibbonStep(Canvas& canvas, const StrokePoint& dab) {
    stroke_dab_count_++;
    Layer* layer = ResolveTargetLayer(canvas);
    if (!layer || !layer->IsVisible() || layer->Type() == LayerType::Folder || layer->IsLocked() ||
        layer->IsLinework()) {
        return;
    }
    const double width = std::max(kMinWidthPx, PressureDiameter(params_, dab.pressure));
    if (!ribbon_has_last_) {
        ribbon_has_last_ = true;
        ribbon_last_pos_ = dab.pos;
        ribbon_last_width_ = width;
        return;
    }
    Segment seg;
    seg.p0 = ribbon_last_pos_;
    seg.d = dab.pos - ribbon_last_pos_;
    seg.len2 = seg.d.LengthSquared();
    seg.len = std::sqrt(seg.len2);
    if (seg.len < kMinSegmentPx) {
        return;
    }
    seg.w0 = ribbon_last_width_;
    seg.w1 = width;
    seg.arc0 = ribbon_arc_;
    if (!ribbon_first_segment_) {
        const double turn = std::atan2(ribbon_last_dir_.x * seg.d.y - ribbon_last_dir_.y * seg.d.x,
                                       ribbon_last_dir_.x * seg.d.x + ribbon_last_dir_.y * seg.d.y);
        seg.back_px = JointOverlap(std::max(seg.w0, seg.w1) / 2, turn);
    }

    const BrushTip* tip = params_.custom_tip.get();
    const double aspect = (tip && tip->Height() > 0) ? static_cast<double>(tip->Width()) / tip->Height() : 1;
    const double repeat_px = std::max(kMinWidthPx, std::max(seg.w0, seg.w1) * aspect *
                                                       std::clamp(params_.ribbon_scale, kMinRibbonScale, kMaxRibbonScale));
    const double alpha = std::clamp<double>(params_.density * PressureRatio(params_.min_density_ratio, dab.pressure), 0, 1);
    const double reach = std::max(seg.w0, seg.w1) / 2 + 1;
    const RectI bounds(
        std::max(0, static_cast<int32_t>(std::floor(std::min(seg.p0.x, dab.pos.x) - reach))),
        std::max(0, static_cast<int32_t>(std::floor(std::min(seg.p0.y, dab.pos.y) - reach))),
        std::min(canvas.Width() - 1, static_cast<int32_t>(std::ceil(std::max(seg.p0.x, dab.pos.x) + reach))),
        std::min(canvas.Height() - 1, static_cast<int32_t>(std::ceil(std::max(seg.p0.y, dab.pos.y) + reach))));

    ribbon_last_pos_ = dab.pos;
    ribbon_last_width_ = width;
    ribbon_last_dir_ = seg.d;
    ribbon_arc_ += seg.len;
    ribbon_first_segment_ = false;
    if (bounds.x0 > bounds.x1 || bounds.y0 > bounds.y1) {
        return;
    }

    SparseGrid& grid = TargetGrid(*layer);
    const Selection& selection = canvas.GetSelection();
    const bool has_selection = selection.HasSelection();
    const bool erase = (params_.mode == BrushPaintMode::Eraser);
    const bool lock_alpha = layer->IsLockTransparency() && !paints_mask_;
    std::vector<std::pair<int32_t, int32_t>> modified;
    for (int32_t ty = bounds.y0 / Tile::SIZE; ty <= bounds.y1 / Tile::SIZE; ++ty) {
        for (int32_t tx = bounds.x0 / Tile::SIZE; tx <= bounds.x1 / Tile::SIZE; ++tx) {
            const uint64_t key = SparseGrid::MakeKey(tx, ty);
            if (!stroke_old_tiles_.contains(key)) {
                const Tile* orig = grid.GetTile(tx, ty);
                stroke_old_tiles_[key] = orig ? std::make_shared<Tile>(*orig) : nullptr;
            }
            const Tile* before = stroke_old_tiles_[key].get();
            Tile* tile = nullptr;
            std::vector<uint8_t>& cover = ribbon_coverage_[key];
            if (cover.empty()) {
                cover.assign(Tile::PIXEL_COUNT, 0);
            }
            bool touched = false;
            const int32_t left = tx * Tile::SIZE;
            const int32_t top = ty * Tile::SIZE;
            for (int32_t y = std::max(bounds.y0, top); y <= std::min(bounds.y1, top + Tile::SIZE - 1); ++y) {
                for (int32_t x = std::max(bounds.x0, left); x <= std::min(bounds.x1, left + Tile::SIZE - 1); ++x) {
                    const double cov = alpha * Coverage(seg, Vec2(x + kPixelCenter, y + kPixelCenter), repeat_px, tip);
                    const auto cov8 = static_cast<uint8_t>(std::lround(cov * kMaxChannel));
                    const size_t idx = static_cast<size_t>(y - top) * Tile::SIZE + static_cast<size_t>(x - left);
                    if (cov8 <= cover[idx] || (has_selection && !selection.IsSelected(x, y))) {
                        continue;
                    }
                    cover[idx] = cov8;
                    if (!tile) {
                        tile = grid.GetOrCreateTile(tx, ty);
                    }
                    const Color32 orig = before ? before->Data()[idx] : Color32::Transparent();
                    tile->Data()[idx] = Compose(orig, BaseColor(), cov8 / static_cast<double>(kMaxChannel),
                                                erase, lock_alpha);
                    touched = true;
                }
            }
            if (touched) {
                tile->MarkDirty();
                modified.emplace_back(tx, ty);
            }
        }
    }
    NoteDirty(modified, bounds);
}

} // namespace Draw
