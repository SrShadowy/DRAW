#include "canvas_auto_shape_handler.hpp"
#include "canvas_auto_shape_redraw.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_stroke_queue.hpp"
#include "canvas_widget.hpp"
#include "../../brush/stroke_auto_shape_stretch.hpp"
#include "../common/ui_text.hpp"

#include <QPolygonF>
#include <algorithm>
#include <utility>
#include <vector>

namespace Draw {

namespace {

// Raio da "caneta parada" na TELA (o tremor da mão não depende do zoom).
constexpr double kHoldRadiusScreenPx = 4;
// Quanto o "Aplicado" fica no overlay.
constexpr int kAppliedNoticeMs = 1500;
// Traço ainda alcançando a caneta quando a espera acaba: tenta de novo daqui a pouco.
constexpr int kBehindRetryMs = 50;
constexpr int kPreviewAlpha = 120;
constexpr double kPreviewLinePx = 1;
constexpr QColor kPreviewLine{74, 144, 226};

QString ShapeName(AutoShapeKind kind) {
    switch (kind) {
        case AutoShapeKind::Line: return UiText::tr("Reta");
        case AutoShapeKind::Ellipse: return UiText::tr("Elipse");
        case AutoShapeKind::Circle: return UiText::tr("Círculo");
        case AutoShapeKind::Rectangle: return UiText::tr("Retângulo");
        case AutoShapeKind::Square: return UiText::tr("Quadrado");
        case AutoShapeKind::Triangle: return UiText::tr("Triângulo");
        case AutoShapeKind::Quadrilateral: return UiText::tr("Quadrilátero");
        case AutoShapeKind::None: break;
    }
    return {};
}

// O overlay é compartilhado (autosave, coop): a forma só aparece se ele estiver livre ou já for dela.
CanvasBusyOverlay* FreeOverlay(CanvasWidget& w) {
    CanvasBusyOverlay* overlay = w.BusyOverlay();
    if (!overlay || (overlay->IsBusy() && overlay->Source() != BusySource::AutoShape)) {
        return nullptr;
    }
    return overlay;
}

// O caminho até a cauda parada (a mesma conta do soltar).
std::vector<Vec2> PathBeforeTail(const std::vector<StrokePoint>& points, size_t tail_begin) {
    std::vector<Vec2> path;
    path.reserve(tail_begin + 1);
    for (size_t i = 0; i <= tail_begin && i < points.size(); ++i) {
        path.push_back(points[i].pos);
    }
    return path;
}

double MedianPressure(const std::vector<StrokePoint>& points, size_t count) {
    std::vector<double> pressures;
    pressures.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        pressures.push_back(points[i].pressure);
    }
    const auto middle = pressures.begin() + static_cast<std::ptrdiff_t>(count / 2);
    std::nth_element(pressures.begin(), middle, pressures.end());
    return pressures[count / 2];
}

} // namespace

void CanvasAutoShapeHandler::RecordPoint(CanvasWidget& w, const StrokePoint& point, bool first) {
    if (first) {
        w.auto_shape_.points.clear();
        w.auto_shape_.hold.reset();
    }
    if (!w.auto_shape_.settings.enabled) {
        return;
    }
    w.auto_shape_.points.push_back(point);
    const double radius = kHoldRadiusScreenPx / w.ViewportZoom();
    if (first || (point.pos - w.auto_shape_.hint.anchor).Length() > radius) {
        RestartHint(w, point.pos);   // andou: a contagem do aviso recomeça
    }
}

void CanvasAutoShapeHandler::RestartHint(CanvasWidget& w, Vec2 anchor) {
    AutoShapeHint& hint = w.auto_shape_.hint;
    if (!hint.connected) {
        hint.timer.setSingleShot(true);
        QObject::connect(&hint.timer, &QTimer::timeout, &w, [&w]() { OnHintTimer(w); });
        hint.connected = true;
    }
    if (hint.phase != 0) {
        HideHint(w);
    }
    hint.anchor = anchor;
    hint.timer.start(w.auto_shape_.settings.hold_ms / 2);
}

void CanvasAutoShapeHandler::OnHintTimer(CanvasWidget& w) {
    AutoShapeHint& hint = w.auto_shape_.hint;
    if (!w.brush_engine_.IsInStroke() || !w.auto_shape_.settings.enabled) {
        HideHint(w);
        return;
    }
    if (hint.phase != 0 && CanvasStrokeQueue::PendingCount(w) > 0) {
        hint.timer.start(kBehindRetryMs);
        return;
    }
    CanvasBusyOverlay* overlay = FreeOverlay(w);
    if (hint.phase == 0) {
        if (overlay) {
            overlay->ShowBusy(UiText::tr("Identificando forma..."), BusySource::AutoShape);
        }
        hint.phase = 1;
        hint.timer.start(w.auto_shape_.settings.hold_ms - w.auto_shape_.settings.hold_ms / 2);
        return;
    }
    const double radius = kHoldRadiusScreenPx / w.ViewportZoom();
    const HeldTail tail = FindHeldTail(w.auto_shape_.points, 0, radius);
    const AutoShape shape = RecognizeAutoShape(PathBeforeTail(w.auto_shape_.points, tail.begin));
    if (overlay) {
        if (shape.kind == AutoShapeKind::None) {
            overlay->ShowNotice(UiText::tr("Nenhuma forma reconhecida"), BusyTone::Warning, 0,
                                BusySource::AutoShape);
        } else {
            overlay->ShowNotice(ShapeName(shape.kind) + UiText::tr(" — mova para ajustar, solte para aplicar"), BusyTone::Info, 0,
                                BusySource::AutoShape);
        }
    }
    hint.phase = 2;
    if (shape.kind != AutoShapeKind::None) {
        w.auto_shape_.hold = AutoShapeHold{shape, shape, w.cursor_canvas_pos_};
        hint.anchor = w.auto_shape_.points.back().pos;   // o tremor passa a contar daqui, como o da forma
        w.update();
    }
}

bool CanvasAutoShapeHandler::HandleMove(CanvasWidget& w, const CanvasPointerEvent& ev) {
    std::optional<AutoShapeHold>& hold = w.auto_shape_.hold;
    const bool pressed = ev.is_tablet ? ev.pressure > 0 : w.is_mouse_drawing_;
    if (!hold || !pressed || !w.brush_engine_.IsInStroke()) {
        return false;
    }
    w.UpdateCursorAt(ev.screen_pt);
    if (hold->dropped) {
        return true;
    }
    if (!hold->moving && (ev.canvas_pos - hold->grab).Length() <= kHoldRadiusScreenPx / w.ViewportZoom()) {
        return false;   // só tremor: segue como antes
    }
    if (!hold->moving) {
        hold->moving = true;
        w.catch_up_timer_.stop();   // o traço à mão para onde está
    }
    const Vec2 origin = w.MapScreenToCanvas(QPointF(0, 0));
    const double zoom = w.ViewportZoom();
    AutoShapeStretch stretch;
    stretch.grab = hold->grab;
    stretch.to = ev.canvas_pos;
    stretch.screen_right = (w.MapScreenToCanvas(QPointF(1, 0)) - origin) * zoom;
    stretch.screen_up = (origin - w.MapScreenToCanvas(QPointF(0, 1))) * zoom;
    stretch.keep_proportion = w.ModifierHeld(ModifierFunction::TransformKeepAspect, ev.modifiers);
    hold->fitted = StretchAutoShape(hold->recognized, stretch);
    w.update();
    return true;
}

bool CanvasAutoShapeHandler::Drop(CanvasWidget& w) {
    std::optional<AutoShapeHold>& hold = w.auto_shape_.hold;
    if (!hold || hold->dropped || !w.brush_engine_.IsInStroke()) {
        return false;
    }
    hold->dropped = true;
    w.catch_up_timer_.stop();
    HideHint(w);
    w.update();
    return true;
}

void CanvasAutoShapeHandler::DrawOverlay(QPainter& painter, const CanvasWidget& w) {
    const std::optional<AutoShapeHold>& hold = w.auto_shape_.hold;
    if (!hold || hold->dropped) {
        return;
    }
    QPolygonF outline;
    for (const Vec2 p : hold->fitted.path) {
        outline << QPointF(p.x, p.y);
    }
    const Color32 ink = w.brush_engine_.ActiveColor();
    const QColor color = ink.a == 0 ? QColor(255, 255, 255, kPreviewAlpha) : QColor(ink.r, ink.g, ink.b, kPreviewAlpha);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(color, w.brush_engine_.Params().size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolyline(outline);
    QPen line(kPreviewLine, kPreviewLinePx);
    line.setCosmetic(true);
    painter.setPen(line);
    painter.drawPolyline(outline);
    painter.restore();
}

void CanvasAutoShapeHandler::HideHint(CanvasWidget& w) {
    AutoShapeHint& hint = w.auto_shape_.hint;
    hint.timer.stop();
    if (hint.phase != 0) {
        if (CanvasBusyOverlay* overlay = w.BusyOverlay()) {
            overlay->HideBusyFor(BusySource::AutoShape);
        }
    }
    hint.phase = 0;
}

void CanvasAutoShapeHandler::NotifyDrawing(CanvasWidget& w, AutoShapeKind kind) {
    if (CanvasBusyOverlay* overlay = FreeOverlay(w)) {
        overlay->ShowBusy(ShapeName(kind) + UiText::tr(" — desenhando..."), BusySource::AutoShape);
    }
}

void CanvasAutoShapeHandler::NotifyApplied(CanvasWidget& w, AutoShapeKind kind) {
    if (CanvasBusyOverlay* overlay = FreeOverlay(w)) {
        overlay->ShowNotice(UiText::tr("Aplicado: ") + ShapeName(kind), BusyTone::Info, kAppliedNoticeMs,
                            BusySource::AutoShape);
    }
}

CanvasAutoShapeHandler::OldTiles CanvasAutoShapeHandler::CaptureFreehandOldTiles(const CanvasWidget& w) {
    if (!w.auto_shape_.settings.enabled) {
        return {};
    }
    return w.brush_engine_.StrokeOldTiles();
}

bool CanvasAutoShapeHandler::TryApply(CanvasWidget& w, double release_ms, const OldTiles& freehand_old) {
    HideHint(w);
    std::vector<StrokePoint> points = std::move(w.auto_shape_.points);
    w.auto_shape_.points.clear();
    const std::optional<AutoShapeHold> hold = std::exchange(w.auto_shape_.hold, std::nullopt);
    Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    if (!w.auto_shape_.settings.enabled || !layer || freehand_old.empty() || points.size() < 2 || (hold && hold->dropped)) {
        return false;
    }
    const HeldTail tail = FindHeldTail(points, release_ms, kHoldRadiusScreenPx / w.ViewportZoom());
    const bool adjusted = hold && hold->moving;   // a pessoa já viu a forma e mexeu nela
    if (!adjusted && tail.held_ms < w.auto_shape_.settings.hold_ms) {
        return false;
    }
    const AutoShape shape = adjusted ? hold->fitted : RecognizeAutoShape(PathBeforeTail(points, tail.begin));
    if (shape.kind == AutoShapeKind::None) {
        return false;
    }

    CanvasAutoShapeRedraw::Plan plan;
    plan.shape = shape;
    plan.pressure = MedianPressure(points, tail.begin + 1);
    plan.start_ms = points.front().timestamp;
    plan.layer_id = layer->Id();
    plan.on_mask = w.brush_engine_.PaintsMask();   // F25: a forma sai onde o traço saiu
    CanvasAutoShapeRedraw::Start(w, std::move(plan), freehand_old);
    return true;
}

} // namespace Draw
