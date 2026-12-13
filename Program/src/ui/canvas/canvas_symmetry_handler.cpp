#include "canvas_symmetry_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include <QPainter>
#include <cmath>

namespace Draw {

namespace {

// Desenho dos eixos (caneta cosmética, raios em px de tela).
constexpr int kAxisRed = 200;
constexpr int kAxisGreen = 90;
constexpr int kAxisBlue = 200;
constexpr int kAxisAlpha = 170;
constexpr double kCenterHandleRadiusPx = 4.0;
constexpr double kCenterEditHandleRadiusPx = 6.0;   // com a ferramenta Régua ativa
// Raio de acerto da alça do centro, em px de tela.
constexpr double kCenterHitRadiusPx = 9.0;
constexpr double kFullTurnDeg = 360.0;

QPen AxisPen() {
    QPen pen(QColor(kAxisRed, kAxisGreen, kAxisBlue, kAxisAlpha));
    pen.setCosmetic(true);
    return pen;
}

// Ângulo em [-pi, pi], a faixa de StrokePoint::azimuth.
[[nodiscard]] double WrapAngle(double angle_rad) noexcept {
    return std::atan2(std::sin(angle_rad), std::cos(angle_rad));
}

[[nodiscard]] double WrapDegrees(double angle_deg) noexcept {
    const double wrapped = std::fmod(angle_deg, kFullTurnDeg);
    return wrapped < 0 ? wrapped + kFullTurnDeg : wrapped;
}

} // namespace

void CanvasSymmetryHandler::EnsureCenter(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (!w.canvas_ || state.centered_for == w.canvas_.get()) {
        return;
    }
    state.settings.center = Vec2(w.canvas_->Width() * 0.5, w.canvas_->Height() * 0.5);
    state.centered_for = w.canvas_.get();
}

const SymmetrySettings& CanvasSymmetryHandler::Settings(CanvasWidget& w) {
    EnsureCenter(w);
    return w.guide_state_.symmetry.settings;
}

void CanvasSymmetryHandler::SetMode(CanvasWidget& w, SymmetryMode mode, int radial_count) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    const int count = ClampRadialCount(radial_count);
    if (state.settings.mode == mode && state.settings.radial_count == count) {
        return;
    }
    state.settings.mode = mode;
    state.settings.radial_count = count;
    if (mode != SymmetryMode::Off) {
        state.last_on_mode = mode;
    }
    EnsureCenter(w);
    w.update();
    emit w.symmetryChanged(mode, count);
}

void CanvasSymmetryHandler::Toggle(CanvasWidget& w) {
    const CanvasSymmetryState& state = w.guide_state_.symmetry;
    const SymmetryMode mode =
        state.settings.mode == SymmetryMode::Off ? state.last_on_mode : SymmetryMode::Off;
    SetMode(w, mode, state.settings.radial_count);
}

bool CanvasSymmetryHandler::StrokeHasCopies(const CanvasWidget& w) {
    return !w.guide_state_.symmetry.stroke_copies.empty();
}

StrokePoint CanvasSymmetryHandler::Mapped(const CanvasWidget& w, const SymmetryCopy& copy,
                                          const StrokePoint& point) {
    StrokePoint mapped = point;
    mapped.pos = copy.Apply(point.pos, w.guide_state_.symmetry.settings.center);
    if (point.tilt != 0) {   // caneta em pé não tem direção: o azimute fica como veio
        mapped.azimuth = WrapAngle(copy.ApplyAzimuth(point.azimuth));
    }
    return mapped;
}

// O desfazer fica com o PRIMEIRO retrato de cada ladrilho (AdoptOld* não sobrescreve). Como o
// original e as cópias pintam sempre na mesma ordem e são colhidos nessa ordem, o primeiro retrato
// é o de antes do gesto inteiro.
void CanvasSymmetryHandler::AdoptOldTiles(CanvasWidget& w, const BrushEngine& engine) {
    if (!w.stroke_tx_) {
        return;
    }
    const int layer_id = w.guide_state_.symmetry.stroke_layer_id;
    w.stroke_tx_->AdoptOldTiles(layer_id, engine.StrokeOldTiles());
    w.stroke_tx_->AdoptOldWetTiles(layer_id, engine.StrokeOldWetTiles());
}

void CanvasSymmetryHandler::Collect(CanvasWidget& w, const BrushEngine& engine) {
    w.pending_dirty_tiles_.MarkRects(engine.LastDirtyTiles(), engine.LastDirtyTileRects());
    const QRect dirty_screen = CanvasStrokeHandler::MapCanvasRectToScreen(w, engine.LastDirtyRect());
    if (!dirty_screen.isEmpty()) {
        w.update(dirty_screen);
    }
    AdoptOldTiles(w, engine);
}

void CanvasSymmetryHandler::BeginStroke(CanvasWidget& w, const StrokePoint& first) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    state.stroke_copies.clear();
    Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    if (state.settings.mode == SymmetryMode::Off || !layer || !w.stroke_tx_) {
        return;
    }
    if (w.CoopBlocksEdit("Simetria")) {
        return;   // na sala só o traço original vale; o aviso já saiu
    }
    EnsureCenter(w);
    state.stroke_copies = SymmetryCopies(state.settings);
    while (state.engines.size() < state.stroke_copies.size()) {
        state.engines.push_back(std::make_unique<BrushEngine>());
    }

    state.stroke_layer_id = layer->Id();
    const BrushEngine& main = w.brush_engine_;
    AdoptOldTiles(w, main);   // o retrato do original entra antes do das cópias
    for (size_t i = 0; i < state.stroke_copies.size(); ++i) {
        const SymmetryCopy& copy = state.stroke_copies[i];
        BrushEngine& engine = *state.engines[i];
        BrushParams params = main.Params();
        params.tip_angle_deg = WrapDegrees(copy.ApplyTipAngleDeg(params.tip_angle_deg, params.follow_direction));
        engine.SetParams(params);
        engine.SetActiveColor(main.ActiveColor());
        engine.SetStabilizerLevel(main.StabilizerLevel());
        engine.SetTargetLayerId(layer->Id());
        engine.BeginStroke(*w.canvas_, Mapped(w, copy, first));
        Collect(w, engine);
    }
}

void CanvasSymmetryHandler::UpdateStroke(CanvasWidget& w, const StrokePoint& point) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (state.stroke_copies.empty() || !w.canvas_) {
        return;
    }
    AdoptOldTiles(w, w.brush_engine_);
    for (size_t i = 0; i < state.stroke_copies.size(); ++i) {
        BrushEngine& engine = *state.engines[i];
        engine.UpdateStroke(*w.canvas_, Mapped(w, state.stroke_copies[i], point));
        Collect(w, engine);
    }
}

void CanvasSymmetryHandler::StepCatchUp(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (state.stroke_copies.empty() || !w.canvas_) {
        return;
    }
    AdoptOldTiles(w, w.brush_engine_);
    for (size_t i = 0; i < state.stroke_copies.size(); ++i) {
        BrushEngine& engine = *state.engines[i];
        if (engine.StepCatchUp(*w.canvas_)) {
            Collect(w, engine);
        }
    }
}

bool CanvasSymmetryHandler::EndStroke(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (state.stroke_copies.empty() || !w.canvas_) {
        return false;
    }
    AdoptOldTiles(w, w.brush_engine_);
    for (size_t i = 0; i < state.stroke_copies.size(); ++i) {
        BrushEngine& engine = *state.engines[i];
        engine.EndStroke(*w.canvas_);
        Collect(w, engine);
        engine.ClearStrokeOldTiles();
        engine.ClearStrokeOldWetTiles();
    }
    state.stroke_copies.clear();
    return true;
}

bool CanvasSymmetryHandler::HandlePress(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (state.settings.mode == SymmetryMode::Off) {
        return false;
    }
    EnsureCenter(w);
    const double hit = kCenterHitRadiusPx / w.ViewportZoom();
    if ((state.settings.center - canvas_pos).Length() > hit) {
        return false;
    }
    state.dragging_center = true;
    return true;
}

bool CanvasSymmetryHandler::HandleMove(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (!state.dragging_center) {
        return false;
    }
    state.settings.center = canvas_pos;
    w.update();
    return true;
}

bool CanvasSymmetryHandler::HandleRelease(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    const bool was_dragging = state.dragging_center;
    state.dragging_center = false;
    return was_dragging;
}

void CanvasSymmetryHandler::DrawOverlay(QPainter& painter, CanvasWidget& w) {
    const CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (state.settings.mode == SymmetryMode::Off || !w.canvas_) {
        return;
    }
    EnsureCenter(w);
    const Vec2 center = state.settings.center;
    // Comprido o bastante para atravessar a folha de qualquer ponto dela.
    const double reach = (center - Vec2(w.canvas_->Width() * 0.5, w.canvas_->Height() * 0.5)).Length() +
                         std::hypot(w.canvas_->Width(), w.canvas_->Height());

    painter.save();
    painter.setPen(AxisPen());
    painter.setBrush(Qt::NoBrush);
    const SymmetryMode mode = state.settings.mode;
    if (mode == SymmetryMode::LeftRight || mode == SymmetryMode::Quadrants) {
        painter.drawLine(QPointF(center.x, center.y - reach), QPointF(center.x, center.y + reach));
    }
    if (mode == SymmetryMode::TopBottom || mode == SymmetryMode::Quadrants) {
        painter.drawLine(QPointF(center.x - reach, center.y), QPointF(center.x + reach, center.y));
    }
    if (mode == SymmetryMode::Radial) {
        const int count = ClampRadialCount(state.settings.radial_count);
        for (int i = 0; i < count; ++i) {
            const double angle = 2 * kPi * i / count;
            painter.drawLine(QPointF(center.x, center.y),
                             QPointF(center.x + std::cos(angle) * reach, center.y + std::sin(angle) * reach));
        }
    }
    const bool editing = w.active_tool_id_ == ToolId::Ruler;
    const double radius = (editing ? kCenterEditHandleRadiusPx : kCenterHandleRadiusPx) / w.ViewportZoom();
    painter.setBrush(QColor(kAxisRed, kAxisGreen, kAxisBlue, kAxisAlpha));
    painter.drawEllipse(QPointF(center.x, center.y), radius, radius);
    painter.restore();
}

} // namespace Draw
