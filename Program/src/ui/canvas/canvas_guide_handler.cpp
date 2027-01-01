#include "canvas_guide_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/linework/linework_editing.hpp"
#include <QPainter>
#include <QPolygonF>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

// Desenho da guia. Larguras e raios em px de tela (caneta cosmética).
constexpr int kGuideLineAlpha = 120;
constexpr int kGuideMainLineAlpha = 210;       // régua e horizonte
constexpr int kHorizonGray = 60;               // cinza escuro: aparece sobre o papel claro
constexpr double kGuideHandleRadiusPx = 4.0;
constexpr double kGuideEditHandleRadiusPx = 6.0;   // com a ferramenta Régua ativa
// Linhas de fuga por lado da folha: cada ponto de fuga liga a pontos espalhados pela borda, então
// a folha fica coberta mesmo com o ponto de fuga longe.
constexpr int kPerspectiveLinesPerSide = 6;

// Uma cor por ponto de fuga (azul, laranja, verde), a mesma convenção dos programas de desenho.
QColor VanishingColor(size_t index, int alpha) {
    constexpr std::array<std::array<int, 3>, kMaxVanishingPoints> kRgb = {{
        {74, 144, 226},
        {240, 140, 50},
        {80, 190, 110},
    }};
    const auto& rgb = kRgb[index % kMaxVanishingPoints];
    return QColor(rgb[0], rgb[1], rgb[2], alpha);
}

QPen CosmeticPen(const QColor& color) {
    QPen pen(color);
    pen.setCosmetic(true);
    return pen;
}

[[nodiscard]] double Distance(Vec2 a, Vec2 b) noexcept {
    return (a - b).Length();
}

// Reta por `through` na direção de `towards`, comprida o bastante para atravessar a folha.
void DrawLineAcross(QPainter& painter, Vec2 through, Vec2 towards, const Canvas& canvas) {
    const Vec2 delta = towards - through;
    const double length = delta.Length();
    if (length <= 0) {
        return;
    }
    const Vec2 center(canvas.Width() * 0.5, canvas.Height() * 0.5);
    const double reach = Distance(through, center) + std::hypot(canvas.Width(), canvas.Height());
    const Vec2 step = delta / length * reach;
    painter.drawLine(QPointF(through.x - step.x, through.y - step.y),
                     QPointF(through.x + step.x, through.y + step.y));
}

void DrawHandle(QPainter& painter, Vec2 at, const QColor& color, double radius_px, double zoom) {
    const double radius = radius_px / zoom;
    painter.setPen(CosmeticPen(QColor(255, 255, 255, kGuideMainLineAlpha)));
    painter.setBrush(color);
    painter.drawEllipse(QPointF(at.x, at.y), radius, radius);
    painter.setBrush(Qt::NoBrush);
}

// A elipse ou a curva, do mesmo jeito que o traço a percorre; com a Régua, as alças dela.
void DrawGuidePath(QPainter& painter, const StrokeGuide& guide, bool editing, double zoom) {
    const QColor color = VanishingColor(0, kGuideMainLineAlpha);
    const GuidePath path = guide.Path();
    QPolygonF line;
    line.reserve(static_cast<qsizetype>(path.Points().size()));
    for (const Vec2& point : path.Points()) {
        line << QPointF(point.x, point.y);
    }
    painter.setPen(CosmeticPen(color));
    painter.drawPolyline(line);
    if (!editing || path.Empty()) {
        return;
    }
    if (guide.kind == GuideKind::Curve) {
        for (const Vec2& node : guide.curve_nodes) {
            DrawHandle(painter, node, color, kGuideEditHandleRadiusPx, zoom);
        }
        return;
    }
    DrawHandle(painter, guide.ellipse.center, color, kGuideHandleRadiusPx, zoom);
    for (const Vec2& handle : EllipseRimHandles(guide.ellipse)) {
        DrawHandle(painter, handle, color, kGuideEditHandleRadiusPx, zoom);
    }
}

void DrawVanishingFan(QPainter& painter, Vec2 vanishing, const Canvas& canvas) {
    const double w = canvas.Width();
    const double h = canvas.Height();
    for (int i = 0; i < kPerspectiveLinesPerSide; ++i) {
        const double t = (i + 0.5) / kPerspectiveLinesPerSide;
        DrawLineAcross(painter, vanishing, Vec2(w * t, 0), canvas);
        DrawLineAcross(painter, vanishing, Vec2(w * t, h), canvas);
        DrawLineAcross(painter, vanishing, Vec2(0, h * t), canvas);
        DrawLineAcross(painter, vanishing, Vec2(w, h * t), canvas);
    }
}

} // namespace

void CanvasGuideHandler::SetKind(CanvasWidget& w, GuideKind kind) {
    CanvasGuideState& state = w.guide_state_;
    if (state.guide.kind == kind) {
        return;
    }
    state.guide.kind = kind;
    if (kind != GuideKind::Off) {
        state.last_on_kind = kind;
    }
    if (VanishingCountOf(kind) > 0 && state.guide.vanishing_kind != kind && w.canvas_) {
        PlaceDefaultVanishingPoints(state.guide, kind, w.canvas_->Width(), w.canvas_->Height());
    }
    w.update();
    emit w.guideKindChanged(kind);
}

void CanvasGuideHandler::Toggle(CanvasWidget& w) {
    const CanvasGuideState& state = w.guide_state_;
    SetKind(w, state.guide.kind == GuideKind::Off ? state.last_on_kind : GuideKind::Off);
}

void CanvasGuideHandler::PlaceRuler(CanvasWidget& w, Vec2 a, Vec2 b) {
    StrokeGuide& guide = w.guide_state_.guide;
    guide.ruler_a = a;
    guide.ruler_b = b;
    guide.has_ruler = true;
    SetKind(w, GuideKind::RulerOnLine);
    w.update();
}

const StrokeGuide& CanvasGuideHandler::Guide(const CanvasWidget& w) {
    return w.guide_state_.guide;
}

Vec2 CanvasGuideHandler::SnapStrokePoint(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasGuideState& state = w.guide_state_;
    if (w.brush_engine_.IsInStroke()) {
        return state.snap.Apply(canvas_pos);
    }
    // Primeiro ponto do traço: vira a origem da reta (na régua livre, já em cima dela).
    state.snap.End();
    if (!state.guide.Snaps()) {
        return canvas_pos;
    }
    state.snap.Begin(state.guide, canvas_pos, kGuideDecideDistancePx / w.ViewportZoom());
    return state.snap.Active() ? state.snap.Origin() : canvas_pos;
}

void CanvasGuideHandler::BeginPathStroke(CanvasWidget& w, const StrokePoint& first) {
    CanvasGuideState& state = w.guide_state_;
    if (!state.snap.OnPath()) {
        return;
    }
    state.path_last = first;
    state.held_stabilizer = w.brush_engine_.StabilizerLevel();
    w.brush_engine_.SetStabilizerLevel(static_cast<int>(StabilizerLevel::Off));
}

void CanvasGuideHandler::EndPathStroke(CanvasWidget& w) {
    const std::optional<int> level = std::exchange(w.guide_state_.held_stabilizer, std::nullopt);
    // Trocado no meio do traço, vale o que a pessoa escolheu.
    if (level && w.brush_engine_.StabilizerLevel() == static_cast<int>(StabilizerLevel::Off)) {
        w.brush_engine_.SetStabilizerLevel(*level);
    }
}

Vec2 CanvasGuideHandler::EndStroke(CanvasWidget& w, Vec2 canvas_pos) {
    CanvasGuideState& state = w.guide_state_;
    const Vec2 last = state.snap.Apply(canvas_pos);
    state.snap.End();
    return last;
}

bool CanvasGuideHandler::HandlePress(CanvasWidget& w, Vec2 canvas_pos) {
    if (CanvasSymmetryHandler::HandlePress(w, canvas_pos)) {
        return true;   // F41e: a alça do centro da simetria vem primeiro
    }
    CanvasGuideState& state = w.guide_state_;
    StrokeGuide& guide = state.guide;
    const double hit = kGuideHandleHitRadiusPx / w.ViewportZoom();
    if (guide.UsesPath()) {
        state.path_edit.Press(guide, canvas_pos, hit);
        return true;
    }

    const size_t points = guide.Snaps() ? guide.VanishingCount() : 0;
    if (points > 0) {
        // Perspectiva: pega o ponto de fuga mais próximo; fora das alças, ele pula para o clique.
        size_t nearest = 0;
        for (size_t i = 1; i < points; ++i) {
            if (Distance(guide.vanishing[i], canvas_pos) < Distance(guide.vanishing[nearest], canvas_pos)) {
                nearest = i;
            }
        }
        state.drag = CanvasGuideState::Drag::Vanishing;
        state.drag_index = nearest;
        if (Distance(guide.vanishing[nearest], canvas_pos) > hit) {
            guide.vanishing[nearest] = canvas_pos;
        }
        w.update();
        return true;
    }

    if (guide.has_ruler && Distance(guide.ruler_a, canvas_pos) <= hit) {
        state.drag = CanvasGuideState::Drag::RulerA;
    } else if (guide.has_ruler && Distance(guide.ruler_b, canvas_pos) <= hit) {
        state.drag = CanvasGuideState::Drag::RulerB;
    } else if (guide.has_ruler && DistanceToSegment(canvas_pos, guide.ruler_a, guide.ruler_b) <= hit) {
        // Pelo corpo da régua: ela anda inteira, sem mudar de ângulo.
        state.drag = CanvasGuideState::Drag::RulerBody;
        state.drag_start = canvas_pos;
    } else {
        // Régua nova: só substitui a atual depois de um arraste de verdade (ver HandleMove).
        state.drag = CanvasGuideState::Drag::NewRuler;
        state.drag_start = canvas_pos;
    }
    return true;
}

bool CanvasGuideHandler::HandleMove(CanvasWidget& w, Vec2 canvas_pos) {
    using Drag = CanvasGuideState::Drag;
    if (CanvasSymmetryHandler::HandleMove(w, canvas_pos)) {
        return true;
    }
    CanvasGuideState& state = w.guide_state_;
    StrokeGuide& guide = state.guide;
    // shortcut: Shift fixo prende a régua em passos de 15° (a tabela de modificadoras da F48 não
    // tem essa função); rever junto com a tabela.
    const bool step_angle = w.held_keys_.shift;
    if (guide.UsesPath()) {
        if (state.path_edit.Move(guide, canvas_pos, kGuideClickSlackPx / w.ViewportZoom(), step_angle)) {
            w.update();
        }
        return true;
    }

    switch (state.drag) {
        case Drag::None:
            return true;
        case Drag::Vanishing:
            if (state.drag_index >= guide.VanishingCount()) {
                return true;   // o tipo da guia mudou no meio do arraste
            }
            guide.vanishing[state.drag_index] = canvas_pos;
            break;
        case Drag::NewRuler: {
            if (Distance(state.drag_start, canvas_pos) < kMinRulerLengthPx) {
                return true;
            }
            guide.ruler_a = state.drag_start;
            guide.ruler_b = step_angle ? SnapRulerAngle(guide.ruler_a, canvas_pos, kRulerAngleStepDeg) : canvas_pos;
            guide.has_ruler = true;
            if (guide.kind == GuideKind::Off) {
                SetKind(w, GuideKind::Ruler);
            }
            break;
        }
        case Drag::RulerBody: {
            const Vec2 delta = canvas_pos - state.drag_start;
            guide.ruler_a = guide.ruler_a + delta;
            guide.ruler_b = guide.ruler_b + delta;
            state.drag_start = canvas_pos;
            break;
        }
        case Drag::RulerA:
            guide.ruler_a = step_angle ? SnapRulerAngle(guide.ruler_b, canvas_pos, kRulerAngleStepDeg) : canvas_pos;
            break;
        case Drag::RulerB:
            guide.ruler_b = step_angle ? SnapRulerAngle(guide.ruler_a, canvas_pos, kRulerAngleStepDeg) : canvas_pos;
            break;
    }
    w.update();
    return true;
}

bool CanvasGuideHandler::HandleRelease(CanvasWidget& w) {
    CanvasSymmetryHandler::HandleRelease(w);
    CanvasGuideState& state = w.guide_state_;
    state.drag = CanvasGuideState::Drag::None;
    if (state.path_edit.Release(state.guide)) {
        w.update();
    }
    return true;
}

void CanvasGuideHandler::DrawOverlay(QPainter& painter, const CanvasWidget& w) {
    const StrokeGuide& guide = w.guide_state_.guide;
    if (guide.kind == GuideKind::Off || !w.canvas_) {
        return;
    }
    const Canvas& canvas = *w.canvas_;
    const bool editing = w.active_tool_id_ == ToolId::Ruler;
    const double handle_radius = editing ? kGuideEditHandleRadiusPx : kGuideHandleRadiusPx;
    const double zoom = w.ViewportZoom();

    painter.save();
    painter.setBrush(Qt::NoBrush);
    if (guide.UsesPath()) {
        DrawGuidePath(painter, guide, editing, zoom);
        painter.restore();
        return;
    }
    if (guide.UsesRuler()) {
        if (guide.has_ruler) {
            painter.setPen(CosmeticPen(VanishingColor(0, kGuideMainLineAlpha)));
            DrawLineAcross(painter, guide.ruler_a, guide.ruler_b, canvas);
            if (editing) {
                DrawHandle(painter, guide.ruler_a, VanishingColor(0, kGuideMainLineAlpha), handle_radius, zoom);
                DrawHandle(painter, guide.ruler_b, VanishingColor(0, kGuideMainLineAlpha), handle_radius, zoom);
            }
        }
        painter.restore();
        return;
    }

    const size_t points = guide.Snaps() ? guide.VanishingCount() : 0;
    for (size_t i = 0; i < points; ++i) {
        painter.setPen(CosmeticPen(VanishingColor(i, kGuideLineAlpha)));
        DrawVanishingFan(painter, guide.vanishing[i], canvas);
    }
    if (points >= 2) {
        painter.setPen(CosmeticPen(QColor(kHorizonGray, kHorizonGray, kHorizonGray, kGuideMainLineAlpha)));
        DrawLineAcross(painter, guide.vanishing[0], guide.vanishing[1], canvas);   // horizonte
    }
    for (size_t i = 0; i < points; ++i) {
        DrawHandle(painter, guide.vanishing[i], VanishingColor(i, kGuideMainLineAlpha), handle_radius, zoom);
    }
    painter.restore();
}

} // namespace Draw
