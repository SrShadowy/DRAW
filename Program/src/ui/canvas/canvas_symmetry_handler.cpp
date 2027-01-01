#include "canvas_symmetry_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_stroke_present.hpp"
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
// Passo do ângulo do espelho livre com Shift, em graus.
constexpr double kAxisAngleStepDeg = 15.0;

QPen AxisPen() {
    QPen pen(QColor(kAxisRed, kAxisGreen, kAxisBlue, kAxisAlpha));
    pen.setCosmetic(true);
    return pen;
}

} // namespace

void CanvasSymmetryHandler::EnsureCenter(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (!w.canvas_ || state.centered_for == w.canvas_.get()) {
        return;
    }
    const Vec2 middle(w.canvas_->Width() * 0.5, w.canvas_->Height() * 0.5);
    for (MirrorLine& line : state.settings.loose_lines) {
        line.at = line.at + (middle - state.sheet_middle);
    }
    state.settings.center = middle;
    state.sheet_middle = middle;
    state.centered_for = w.canvas_.get();
}

const SymmetrySettings& CanvasSymmetryHandler::Settings(CanvasWidget& w) {
    EnsureCenter(w);
    return w.guide_state_.symmetry.settings;
}

void CanvasSymmetryHandler::SetMode(CanvasWidget& w, SymmetryMode mode, int radial_count) {
    SymmetrySettings settings = w.guide_state_.symmetry.settings;
    settings.mode = mode;
    settings.radial_count = radial_count;
    Apply(w, settings);
}

void CanvasSymmetryHandler::Apply(CanvasWidget& w, const SymmetrySettings& settings) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    SymmetrySettings& current = state.settings;
    const int radial_count = ClampRadialCount(settings.radial_count);
    const int line_count = ClampFreeLineCount(settings.line_count);
    if (current.mode == settings.mode && current.radial_count == radial_count &&
        current.line_count == line_count && current.axis_angle_rad == settings.axis_angle_rad) {
        return;
    }
    current.mode = settings.mode;
    current.radial_count = radial_count;
    current.line_count = line_count;
    current.axis_angle_rad = settings.axis_angle_rad;
    if (current.mode != SymmetryMode::Off) {
        state.last_on_mode = current.mode;
    }
    EnsureCenter(w);
    if (current.mode == SymmetryMode::LooseLines && current.loose_lines.empty()) {
        AddLooseLine(w);   // o modo já começa valendo, com um espelho em pé no meio
    }
    w.update();
    emit w.symmetryChanged(current);
}

Vec2 CanvasSymmetryHandler::AngleHandle(const CanvasWidget& w) {
    const SymmetrySettings& settings = w.guide_state_.symmetry.settings;
    const double distance = kSymmetryAngleHandleDistancePx / w.ViewportZoom();
    return settings.center +
           Vec2(std::cos(settings.axis_angle_rad), std::sin(settings.axis_angle_rad)) * distance;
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

StrokeCopies CanvasSymmetryHandler::RoomCopies(const CanvasWidget& w) {
    const CanvasSymmetryState& state = w.guide_state_.symmetry;
    return StrokeCopies{state.settings.center, state.stroke_copies};
}

const std::unordered_map<uint64_t, TilePtr>* CanvasSymmetryHandler::RoomOldTiles(const CanvasWidget& w) {
    const CanvasSymmetryState& state = w.guide_state_.symmetry;
    return state.room_stroke ? &state.room_old_tiles : nullptr;
}

void CanvasSymmetryHandler::ReleaseRoomTiles(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    state.room_stroke = false;
    state.room_old_tiles.clear();
}

// O desfazer fica com o PRIMEIRO retrato de cada ladrilho (AdoptOld* não sobrescreve). Como o
// original e as cópias pintam sempre na mesma ordem e são colhidos nessa ordem, o primeiro retrato
// é o de antes do gesto inteiro.
void CanvasSymmetryHandler::AdoptOldTiles(CanvasWidget& w, const BrushEngine& engine) {
    if (!w.stroke_tx_) {
        return;
    }
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    CanvasStrokeHandler::AdoptStrokeOldTiles(*w.stroke_tx_, engine, state.stroke_layer_id);
    if (state.room_stroke) {   // a sala fica com os mesmos retratos, na mesma ordem
        for (const auto& [key, old_tile] : engine.StrokeOldTiles()) {
            state.room_old_tiles.emplace(key, old_tile);
        }
    }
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
    ReleaseRoomTiles(w);
    Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    if (state.settings.mode == SymmetryMode::Off || !layer || !w.stroke_tx_) {
        return;
    }
    EnsureCenter(w);
    state.stroke_copies = SymmetryCopies(state.settings);
    state.room_stroke = !state.stroke_copies.empty() && w.CoopInSession();
    while (state.engines.size() < state.stroke_copies.size()) {
        state.engines.push_back(std::make_unique<BrushEngine>());
    }

    state.stroke_layer_id = layer->Id();
    const BrushEngine& main = w.brush_engine_;
    AdoptOldTiles(w, main);   // o retrato do original entra antes do das cópias
    for (size_t i = 0; i < state.stroke_copies.size(); ++i) {
        const SymmetryCopy& copy = state.stroke_copies[i];
        BrushEngine& engine = *state.engines[i];
        engine.SetParams(copy.MapParams(main.Params()));
        engine.SetActiveColor(main.ActiveColor());
        engine.SetStabilizerLevel(main.StabilizerLevel());
        engine.SetTargetLayerId(layer->Id());
        engine.SetPaintsMask(main.PaintsMask());   // F25: as cópias pintam onde o original pinta
        engine.SetWetStateFromHost(main.WetStateFromHost());   // na sala a umidade é do anfitrião
        const StrokePresentScope present(w, engine);   // traço pesado: a tela acompanha as cópias
        engine.BeginStroke(*w.canvas_, copy.MapPoint(first, state.settings.center));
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
        const StrokePresentScope present(w, engine);
        engine.UpdateStroke(*w.canvas_, state.stroke_copies[i].MapPoint(point, state.settings.center));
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
        const StrokePresentScope present(w, engine);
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
        const StrokePresentScope present(w, engine);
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
    if (state.settings.mode == SymmetryMode::LooseLines) {
        return PressLooseLines(w, canvas_pos);
    }
    const double hit = kCenterHitRadiusPx / w.ViewportZoom();
    if ((state.settings.center - canvas_pos).Length() <= hit) {
        state.drag = CanvasSymmetryState::Drag::Center;
        return true;
    }
    if (state.settings.mode == SymmetryMode::FreeLines && (AngleHandle(w) - canvas_pos).Length() <= hit) {
        state.drag = CanvasSymmetryState::Drag::Angle;
        return true;
    }
    return false;
}

bool CanvasSymmetryHandler::HandleMove(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (state.drag == CanvasSymmetryState::Drag::None) {
        return false;
    }
    if (state.drag == CanvasSymmetryState::Drag::Center) {
        state.settings.center = canvas_pos;
        w.update();
        return true;
    }
    if (state.drag != CanvasSymmetryState::Drag::Angle) {
        MoveLooseLine(w, canvas_pos);
        return true;
    }
    // Ângulo: a primeira linha do espelho passa pelo ponteiro.
    const Vec2 toward = canvas_pos - state.settings.center;
    if (toward.LengthSquared() <= 0) {
        return true;
    }
    SymmetrySettings settings = state.settings;
    settings.axis_angle_rad = std::atan2(toward.y, toward.x);
    // shortcut: Shift fixo prende o ângulo em passos de 15° (a tabela de modificadoras da F48 não
    // tem essa função); rever junto com a tabela.
    if (w.held_keys_.shift) {
        const double step = DegToRad(kAxisAngleStepDeg);
        settings.axis_angle_rad = std::round(settings.axis_angle_rad / step) * step;
    }
    Apply(w, settings);
    return true;
}

bool CanvasSymmetryHandler::HandleRelease(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    const bool was_dragging = state.drag != CanvasSymmetryState::Drag::None;
    state.drag = CanvasSymmetryState::Drag::None;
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
    if (mode == SymmetryMode::LooseLines) {   // cada uma tem o seu meio: não há centro a mostrar
        DrawLooseLines(painter, w, radius);
        painter.restore();
        return;
    }
    if (mode == SymmetryMode::FreeLines) {
        const int lines = ClampFreeLineCount(state.settings.line_count);
        for (int i = 0; i < lines; ++i) {
            const double angle = state.settings.LineAngle(i);
            const Vec2 run = Vec2(std::cos(angle), std::sin(angle)) * reach;
            painter.drawLine(QPointF(center.x - run.x, center.y - run.y),
                             QPointF(center.x + run.x, center.y + run.y));
        }
        if (editing) {   // a alça do ângulo: um anel sobre a primeira linha
            const Vec2 handle = AngleHandle(w);
            painter.drawEllipse(QPointF(handle.x, handle.y), radius, radius);
        }
    }
    painter.setBrush(QColor(kAxisRed, kAxisGreen, kAxisBlue, kAxisAlpha));
    painter.drawEllipse(QPointF(center.x, center.y), radius, radius);
    painter.restore();
}

} // namespace Draw
