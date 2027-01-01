#include "../../tools/stroke_guide.hpp"
#include "canvas_guide_handler.hpp"
#include "canvas_symmetry_handler.hpp"
#include "canvas_widget.hpp"
#include <QPainter>
#include <algorithm>
#include <cmath>

// F41g — simetria com linhas de espelho soltas: criar, pegar, mover, girar, tirar e desenhar. O
// resto da simetria (os traços das cópias e os outros modos) está em canvas_symmetry_handler.cpp.
namespace Draw {

namespace {

using Drag = CanvasSymmetryState::Drag;

// A linha criada pelo botão nasce em pé; cada nova sai um pouco à direita, para não cobrir a outra.
constexpr double kNewLineStepParts = 32;

[[nodiscard]] Vec2 Direction(const MirrorLine& line) noexcept {
    return Vec2(std::cos(line.angle_rad), std::sin(line.angle_rad));
}

[[nodiscard]] Vec2 TurnHandle(const MirrorLine& line, double zoom) noexcept {
    return line.at + Direction(line) * (kSymmetryAngleHandleDistancePx / zoom);
}

// Gira a linha para passar por `toward`; em cima do meio dela não há direção.
void Aim(MirrorLine& line, Vec2 toward, bool step_angle) noexcept {
    const Vec2 run = (step_angle ? SnapRulerAngle(line.at, toward, kRulerAngleStepDeg) : toward) - line.at;
    if (run.LengthSquared() > 0) {
        line.angle_rad = std::atan2(run.y, run.x);
    }
}

} // namespace

void CanvasSymmetryHandler::AddLooseLine(CanvasWidget& w) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    std::vector<MirrorLine>& lines = state.settings.loose_lines;
    if (!w.canvas_ || lines.size() >= kMaxLooseLines) {
        return;
    }
    EnsureCenter(w);
    const double shift = w.canvas_->Width() / kNewLineStepParts * static_cast<double>(lines.size());
    lines.push_back(MirrorLine{state.sheet_middle + Vec2(shift, 0)});
    state.selected_line = lines.size() - 1;
    w.update();
}

void CanvasSymmetryHandler::RemoveLooseLine(CanvasWidget& w, size_t index) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    std::vector<MirrorLine>& lines = state.settings.loose_lines;
    if (state.settings.mode != SymmetryMode::LooseLines || index >= lines.size()) {
        return;
    }
    lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(index));
    state.drag = Drag::None;
    w.update();
    if (lines.empty()) {   // sem linha não há simetria: o botão apaga junto
        SetMode(w, SymmetryMode::Off, state.settings.radial_count);
        return;
    }
    state.selected_line = lines.size() - 1;
}

void CanvasSymmetryHandler::RemoveSelectedLooseLine(CanvasWidget& w) {
    RemoveLooseLine(w, w.guide_state_.symmetry.selected_line);
}

std::optional<size_t> CanvasSymmetryHandler::LooseLineAt(const CanvasWidget& w, Vec2 canvas_pos) {
    const CanvasSymmetryState& state = w.guide_state_.symmetry;
    if (w.active_tool_id_ != ToolId::Ruler || state.settings.mode != SymmetryMode::LooseLines) {
        return std::nullopt;
    }
    std::optional<size_t> nearest;
    double best = kGuideHandleHitRadiusPx / w.ViewportZoom();
    for (size_t i = 0; i < state.settings.loose_lines.size(); ++i) {
        const double distance = state.settings.loose_lines[i].DistanceTo(canvas_pos);
        if (distance <= best) {
            best = distance;
            nearest = i;
        }
    }
    return nearest;
}

bool CanvasSymmetryHandler::PressLooseLines(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    const std::vector<MirrorLine>& lines = state.settings.loose_lines;
    const double zoom = w.ViewportZoom();
    double best = kGuideHandleHitRadiusPx / zoom;
    const auto grab = [&](size_t index, Vec2 handle, Drag drag) {
        const double distance = (handle - canvas_pos).Length();
        if (distance <= best) {
            best = distance;
            state.drag = drag;
            state.selected_line = index;
        }
    };
    for (size_t i = 0; i < lines.size(); ++i) {
        grab(i, lines[i].at, Drag::LineMove);
        grab(i, TurnHandle(lines[i], zoom), Drag::LineTurn);
    }
    if (state.drag == Drag::None && w.guide_state_.guide.kind == GuideKind::Off) {
        state.drag = Drag::LineNew;   // com uma guia ligada, o arraste no vazio é dela
        state.line_start = canvas_pos;
    }
    w.update();
    return state.drag != Drag::None;
}

void CanvasSymmetryHandler::MoveLooseLine(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasSymmetryState& state = w.guide_state_.symmetry;
    std::vector<MirrorLine>& lines = state.settings.loose_lines;
    if (state.drag == Drag::LineNew) {
        const double slack = std::max(kGuideClickSlackPx / w.ViewportZoom(), kMinRulerLengthPx);
        if (lines.size() >= kMaxLooseLines || (canvas_pos - state.line_start).Length() < slack) {
            return;
        }
        lines.push_back(MirrorLine{state.line_start});
        state.selected_line = lines.size() - 1;
        state.drag = Drag::LineTurn;   // daqui em diante o arraste aponta a linha
    }
    if (state.selected_line >= lines.size()) {
        return;
    }
    MirrorLine& line = lines[state.selected_line];
    if (state.drag == Drag::LineMove) {
        line.at = canvas_pos;
    } else {
        // shortcut: o mesmo Shift fixo de 15° da régua (fora da tabela de modificadoras da F48).
        Aim(line, canvas_pos, w.held_keys_.shift);
    }
    w.update();
}

// O pintor chega com a caneta dos eixos. A linha escolhida tem as alças cheias.
void CanvasSymmetryHandler::DrawLooseLines(QPainter& painter, const CanvasWidget& w, double handle_radius) {
    const CanvasSymmetryState& state = w.guide_state_.symmetry;
    const std::vector<MirrorLine>& lines = state.settings.loose_lines;
    const double diagonal = std::hypot(w.canvas_->Width(), w.canvas_->Height());
    const bool editing = w.active_tool_id_ == ToolId::Ruler;
    for (size_t i = 0; i < lines.size(); ++i) {
        const MirrorLine& line = lines[i];
        const Vec2 run = Direction(line) * ((line.at - state.sheet_middle).Length() + diagonal);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(line.at.x - run.x, line.at.y - run.y), QPointF(line.at.x + run.x, line.at.y + run.y));
        if (!editing) {
            continue;
        }
        if (i == state.selected_line) {
            painter.setBrush(painter.pen().color());
        }
        painter.drawEllipse(QPointF(line.at.x, line.at.y), handle_radius, handle_radius);
        painter.setBrush(Qt::NoBrush);   // a de girar é sempre um anel, como no espelho livre
        const Vec2 turn = TurnHandle(line, w.ViewportZoom());
        painter.drawEllipse(QPointF(turn.x, turn.y), handle_radius, handle_radius);
    }
}

} // namespace Draw
