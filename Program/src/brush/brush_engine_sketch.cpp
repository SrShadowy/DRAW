#include "brush_engine.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

// F18 — modo Sketch (motor "sketch" do Krita, que vem dos pincéis procedurais do Harmony).
//
// Contrato, por passo do traço (ponto atual P, pontos já percorridos Q):
//  - raio R = metade do diâmetro pela pressão; Q com |Q − P|² < R² é candidato;
//  - cada candidato vira ligação com probabilidade sketch_density (sorteio do DabRng do traço, um
//    por candidato, sempre consumido: reproduzível, I8);
//  - ligação, com d = Q − P e k = sketch_offset: de P + d·k até Q − d·k (magnetify) ou até P − d·k;
//  - com sketch_link_previous, o passo anterior → P também é desenhado;
//  - a ponta do pincel NÃO é carimbada: ela só define o raio.
// Diferença declarada: o Krita guarda os pontos por EVENTO da caneta; o DRAW, por passo do traço
// (espaçamento), que é o que o motor já produz de forma reproduzível.

namespace {

constexpr int kMinSketchLineWidthPx = 1;
constexpr int kLineDabsPerWidth = 4;      // carimbos por espessura ao longo da ligação
constexpr int kMaxLineDabsPerPx = 2;      // e nunca mais de 2 por px (linhas de 1 px)
constexpr double kZero = 0;
constexpr double kUnit = 1;
constexpr int kHalf = 2;
constexpr int kCellKeyShift = 32;
constexpr double kMsPerSecond = 1000;
// Teto de carimbos de airbrush por evento: uma pausa longa (ou timestamp corrompido) não vira rajada.
constexpr int kMaxAirbrushBurst = 64;

int64_t SketchCellOf(double coord, double cell_px) {
    return static_cast<int64_t>(std::floor(coord / cell_px));
}

uint64_t SketchCellKey(int64_t cx, int64_t cy) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << kCellKeyShift) | static_cast<uint32_t>(cy);
}

} // namespace

// F19 — airbrush. O tempo vem do timestamp do evento (dado do traço, gravado no replay e enviado no
// coop), nunca do relógio: o mesmo traço deposita os mesmos carimbos (I8). Cada carimbo devido é um
// passo comum no último ponto da ponta (com variação/spray, se ligados).
void BrushEngine::AirbrushTick(Canvas& canvas, double event_ms) {
    const double elapsed = event_ms - last_event_ms_;
    last_event_ms_ = event_ms;
    if (!params_.airbrush || !has_airbrush_point_ || !(elapsed > 0)) return;
    const double rate = std::clamp(params_.airbrush_rate, kZero, static_cast<double>(kMaxAirbrushRate));
    airbrush_debt_ += elapsed * rate / kMsPerSecond;
    const int due = static_cast<int>(std::min(std::floor(airbrush_debt_), static_cast<double>(kMaxAirbrushBurst)));
    airbrush_debt_ -= std::floor(airbrush_debt_);
    const StrokePoint at = airbrush_point_;
    for (int i = 0; i < due; ++i) {
        StampDab(canvas, at);
    }
}

void BrushEngine::SketchStep(Canvas& canvas, const StrokePoint& dab) {
    const Vec2 current = dab.pos;
    const double width = std::clamp(params_.sketch_line_width, static_cast<double>(kMinSketchLineWidthPx),
                                    static_cast<double>(kMaxSketchLineWidthPx));
    if (params_.sketch_link_previous && !sketch_points_.empty()) {
        StampLine(canvas, sketch_points_.back(), current, width, dab.pressure);
    }
    const double radius = PressureDiameter(params_, dab.pressure) / kHalf;
    const double threshold = radius * radius;
    const double offset = std::clamp(params_.sketch_offset, kZero, kUnit);
    const double density = std::clamp(params_.sketch_density, kZero, kUnit);
    CollectSketchCandidates(current, radius);
    for (const uint32_t index : sketch_candidates_) {
        const Vec2 old = sketch_points_[index];
        const Vec2 d = old - current;
        if (d.x * d.x + d.y * d.y >= threshold) continue;
        if (dab_rng_.Unit() >= density) continue;
        const Vec2 shift = d * offset;
        const Vec2 end = params_.sketch_magnetify ? old - shift : current - shift;
        StampLine(canvas, current + shift, end, width, dab.pressure);
    }
    AddSketchPoint(current);
}

// Candidatos = pontos das células que o círculo do raio toca, na ORDEM em que entraram no traço:
// o sorteio da densidade cai nos mesmos pontos da varredura linear (mesmos pixels, I8).
void BrushEngine::CollectSketchCandidates(Vec2 center, double radius) {
    sketch_candidates_.clear();
    if (sketch_cell_px_ <= 0) return;
    const auto span = static_cast<int64_t>(std::ceil(radius / sketch_cell_px_));
    const int64_t cx = SketchCellOf(center.x, sketch_cell_px_);
    const int64_t cy = SketchCellOf(center.y, sketch_cell_px_);
    for (int64_t y = cy - span; y <= cy + span; ++y) {
        for (int64_t x = cx - span; x <= cx + span; ++x) {
            const auto it = sketch_cells_.find(SketchCellKey(x, y));
            if (it != sketch_cells_.end()) {
                sketch_candidates_.insert(sketch_candidates_.end(), it->second.begin(), it->second.end());
            }
        }
    }
    std::sort(sketch_candidates_.begin(), sketch_candidates_.end());
}

void BrushEngine::AddSketchPoint(Vec2 point) {
    if (sketch_cell_px_ <= 0) {
        sketch_cell_px_ = std::max(kUnit, params_.size / kHalf);   // maior raio possível (pressão cheia)
    }
    const auto index = static_cast<uint32_t>(sketch_points_.size());
    sketch_points_.push_back(point);
    sketch_cells_[SketchCellKey(SketchCellOf(point.x, sketch_cell_px_), SketchCellOf(point.y, sketch_cell_px_))]
        .push_back(index);
}

// Uma ligação = carimbos redondos e duros de diâmetro `width` ao longo do segmento, pelo mesmo
// caminho de tiles/undo/seleção dos carimbos normais. Ponta personalizada, dureza, achatamento e
// ângulo do pincel não valem para a linha (no Krita a ligação é uma linha, não a ponta).
void BrushEngine::StampLine(Canvas& canvas, Vec2 from, Vec2 to, double width, double pressure) {
    const double saved_size = params_.size;
    const double saved_min_size = params_.min_size_ratio;
    const double saved_hardness = params_.hardness;
    const double saved_roundness = params_.roundness;
    const double saved_angle = params_.tip_angle_deg;
    const bool saved_follow = params_.follow_direction;
    const BrushTipPtr saved_tip = params_.custom_tip;
    const Vec2 saved_last = last_dab_pos_;
    const bool saved_has_last = has_last_dab_pos_;

    params_.size = width;
    params_.min_size_ratio = kUnit;   // a pressão vale para a opacidade, não para a espessura
    params_.hardness = kUnit;
    params_.roundness = kUnit;
    params_.tip_angle_deg = 0;
    params_.follow_direction = false;
    params_.custom_tip = nullptr;

    const double step = std::max(width / kLineDabsPerWidth, kUnit / kMaxLineDabsPerPx);
    const int count = std::max(1, static_cast<int>(std::ceil((to - from).Length() / step)));
    for (int i = 0; i <= count; ++i) {
        const double t = static_cast<double>(i) / count;
        StampOne(canvas, StrokePoint(from + (to - from) * t, pressure), DabVariation{});
    }

    params_.size = saved_size;
    params_.min_size_ratio = saved_min_size;
    params_.hardness = saved_hardness;
    params_.roundness = saved_roundness;
    params_.tip_angle_deg = saved_angle;
    params_.follow_direction = saved_follow;
    params_.custom_tip = saved_tip;
    last_dab_pos_ = saved_last;
    has_last_dab_pos_ = saved_has_last;
}

} // namespace Draw
