#include "brush_engine.hpp"
#include "brush_ink_dynamics.hpp"
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

// F21g — cerdas: cada passo do traço vira um conjunto de sub-carimbos pequenos. Cada cerda guarda a
// própria cor e carga; a tinta é amostrada da tela ANTES de qualquer escrita do passo, então a ordem
// dos sub-carimbos não muda o resultado. Sem cerdas (contagem 0), o motor segue no carimbo único.
// Arquivo separado de brush_engine.cpp (teto G5).

namespace Draw {

namespace {

// Espiral de Vogel: distribuição determinística das cerdas dentro do círculo.
constexpr double kGoldenAngleRad = 2.399963229728653;
constexpr double kQuarterTurnRad = std::numbers::pi / 2;
// Carga e geometria: limites [0,1], metade do diâmetro e raio mínimo de meio pixel.
constexpr double kUnitLow = 0.0;
constexpr double kUnitHigh = 1.0;
constexpr double kHalf = 0.5;

} // namespace

void BrushEngine::UpdateBristleInk(Canvas& canvas, const SparseGrid& grid, Vec2 pos, Color32 active,
                                   size_t index) {
    BristleState& state = bristles_[index];
    InkState ink{active, Color32(RoundChannel(state.r), RoundChannel(state.g), RoundChannel(state.b), active.a),
                 state.r, state.g, state.b};
    double unused_alpha = kUnitHigh;
    UpdateDabInkDynamics(canvas, grid, params_, pos, ink, unused_alpha, /*allow_dry=*/true, stroke_wet_);
    state.r = ink.r;
    state.g = ink.g;
    state.b = ink.b;

    // A carga depositada é a de antes deste passo; depois a cerda retém `persistence` e repõe
    // `ink_charge` da cor ativa.
    const double retained = state.load * params_.persistence;
    state.load = std::clamp(retained + params_.ink_charge * (kUnitHigh - retained), kUnitLow, kUnitHigh);
}

void BrushEngine::StampBristles(Canvas& canvas, const StrokePoint& dab) {
    const int count = std::clamp(params_.bristle_count, 0, kMaxBristles);
    if (count <= 0) {
        return;
    }
    if (stroke_dab_count_ == 0) {
        bristles_.clear();   // primeiro carimbo do traço: começa com a cor ativa, carga cheia
    }
    Layer* layer = ResolveTargetLayer(canvas);
    if (!layer || !layer->IsVisible() || (layer->Type() == LayerType::Folder && !paints_mask_) || layer->IsLocked() ||
        layer->IsLinework()) {
        return;
    }
    const Color32 active = BaseColor();
    const BristleState fresh{static_cast<double>(active.r), static_cast<double>(active.g),
                             static_cast<double>(active.b), kUnitHigh};
    if (static_cast<int>(bristles_.size()) < count) {
        bristles_.resize(static_cast<size_t>(count), fresh);
    }

    const double radius = std::max(kHalf, PressureDiameter(params_, dab.pressure) * kHalf);
    const double open = ClampedPressure(dab.pressure);
    const double fan = radius * params_.bristle_spread * open;
    const double tilt01 = std::clamp(dab.tilt / kQuarterTurnRad, kUnitLow, kUnitHigh);
    const double shift = radius * params_.bristle_tilt * tilt01;
    const Vec2 tilt_dir(std::cos(dab.azimuth), std::sin(dab.azimuth));
    const SparseGrid& grid = layer->Grid();
    const DabVariation base = Sensed(DabVariation{});
    const double width = params_.bristle_width;
    // Cada sub-carimbo enxerga o mesmo "ponto anterior" (direção do traço não muda entre cerdas).
    const Vec2 previous_pos = last_dab_pos_;
    const bool had_previous = has_last_dab_pos_;

    struct BristleStamp {
        Vec2 offset;
        Color32 color;
        double load = kUnitHigh;
    };
    std::vector<BristleStamp> stamps;
    stamps.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double reach = fan * std::sqrt((static_cast<double>(i) + kHalf) / count);
        const double angle = static_cast<double>(i) * kGoldenAngleRad;
        const Vec2 offset{std::cos(angle) * reach + tilt_dir.x * shift,
                          std::sin(angle) * reach + tilt_dir.y * shift};
        const double deposit = bristles_[static_cast<size_t>(i)].load;
        UpdateBristleInk(canvas, grid, dab.pos + offset, active, static_cast<size_t>(i));
        const BristleState& state = bristles_[static_cast<size_t>(i)];
        stamps.push_back({offset,
                          Color32(RoundChannel(state.r), RoundChannel(state.g), RoundChannel(state.b), active.a),
                          deposit});
    }

    // Todos os sub-carimbos do passo numa região paralela só (por ladrilho, na ordem das cerdas). Os
    // modos com lote próprio (mistura) seguem carimbo a carimbo.
    const bool ordered = BrushTileStamper::CanStampOrdered(params_);
    std::vector<DabContext> ctxs;
    std::vector<RectI> bounds;
    std::vector<std::vector<TileWorkItem>> works;
    for (const BristleStamp& stamp : stamps) {
        DabVariation v = base;
        v.offset = stamp.offset;
        v.size_scale *= width;
        v.alpha_scale *= stamp.load;
        if (params_.mode == BrushPaintMode::WaterColor) {
            v.alpha_scale *= kUnitHigh - params_.dilution * kWaterColorDilutionAlphaScale;
        }
        const DabInkOverride override{stamp.color};
        last_dab_pos_ = previous_pos;
        has_last_dab_pos_ = had_previous;
        if (!ordered) {
            StampOne(canvas, dab, v, &override);
            continue;
        }
        DabContext ctx;
        RectI rect{};
        std::vector<TileWorkItem> work;
        if (PrepareDab(canvas, dab, v, &override, ctx, rect, work)) {
            ctxs.push_back(ctx);
            bounds.push_back(rect);
            works.push_back(std::move(work));
        }
    }
    if (ctxs.empty()) {
        return;
    }
    const std::vector<std::vector<std::pair<int32_t, int32_t>>> modified =
        BrushTileStamper::StampOrderedBatch(ctxs, works);
    for (size_t i = 0; i < modified.size(); ++i) {
        DepositWet(canvas, ctxs[i], works[i]);
        NoteDirty(modified[i], bounds[i]);
    }
}

} // namespace Draw
