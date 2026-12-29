#include "canvas_brush_drag_handler.hpp"
#include "canvas_stroke_queue.hpp"
#include "canvas_key_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include <QFontMetrics>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Draw {

namespace {

// Indicador de tamanho e densidade (px de tela).
constexpr int kReadoutGapPx = 8;          // entre o anel e o texto
constexpr int kReadoutPaddingX = 8;
constexpr int kReadoutPaddingY = 4;
constexpr int kReadoutCornerRadius = 4;
constexpr int kReadoutEdgeMarginPx = 4;   // distância mínima da borda do canvas
constexpr int kReadoutBackgroundGray = 20;
constexpr int kReadoutBackgroundAlpha = 200;
constexpr double kReadoutDecimalBelowPx = 10.0;   // abaixo disso o tamanho mostra uma casa decimal
constexpr int kPercentScale = 100;

// Deslocamento que conta num eixo, descontada a folga em volta do ponto inicial.
int BeyondDeadZone(int delta) noexcept {
    if (std::abs(delta) <= kBrushDragDeadZonePx) {
        return 0;
    }
    return delta > 0 ? delta - kBrushDragDeadZonePx : delta + kBrushDragDeadZonePx;
}

QString ReadoutText(const BrushParams& params) {
    const int decimals = params.size < kReadoutDecimalBelowPx ? 1 : 0;
    return UiText::tr("%1 px · densidade %2%")
        .arg(QString::number(params.size, 'f', decimals))
        .arg(static_cast<int>(std::lround(params.density * kPercentScale)));
}

} // namespace

bool CanvasBrushDragHandler::HandlePress(CanvasWidget& w, const CanvasPointerEvent& ev) {
    // shortcut: Ctrl+Alt é fixo (a tabela de modificadoras da F48 guarda uma tecla por função);
    // rever se a tabela passar a aceitar combinações.
    const bool ctrl = w.held_keys_.ctrl || (ev.modifiers & Qt::ControlModifier);
    const bool alt = w.held_keys_.alt || (ev.modifiers & Qt::AltModifier);
    if (!ctrl || !alt) {
        return false;
    }
    if (!ev.is_tablet && ev.button != Qt::LeftButton) {
        return false;
    }
    if (w.transform_tool_.IsActive() || !IsPresetToolCategory(GetToolCategory(w.active_tool_id_))) {
        return false;
    }
    const BrushParams& params = w.brush_engine_.Params();
    w.brush_drag_ = BrushDragState{params.size, params.density};
    w.nav_.mode = CanvasNavigationState::Mode::BrushAdjust;
    w.nav_.start_pos = ev.screen_pt;
    w.update();
    return true;
}

void CanvasBrushDragHandler::Drag(CanvasWidget& w, QPoint screen_pt) {
    const BrushDragSettings& directions = w.input_settings_.brush_drag;
    const int up = BeyondDeadZone(w.nav_.start_pos.y() - screen_pt.y());
    const int right = BeyondDeadZone(screen_pt.x() - w.nav_.start_pos.x());
    const int size_px = directions.down_grows_size ? -up : up;
    const int density_px = directions.left_raises_density ? -right : right;

    const double size = CanvasKeyHandler::BrushSizeAfterSteps(w.brush_drag_.start_size,
                                                              size_px / kBrushDragPxPerSizeStep);
    const double density = CanvasKeyHandler::BrushDensityAfterDelta(w.brush_drag_.start_density,
                                                                    density_px * kBrushDragDensityPerPx);
    CanvasKeyHandler::SetBrushSizeAndDensity(w, size, density);
}

Vec2 CanvasBrushDragHandler::RingCenter(const CanvasWidget& w) {
    if (w.nav_.mode == CanvasNavigationState::Mode::BrushAdjust) {
        return w.MapScreenToCanvas(w.nav_.start_pos);
    }
    // Traço pesado com movimentos guardados: o anel fica na caneta, não no ponto já pintado.
    if (const std::optional<QPointF> live = CanvasStrokeQueue::LiveCursor(w)) {
        return w.MapScreenToCanvas(*live);
    }
    return w.cursor_canvas_pos_;
}

void CanvasBrushDragHandler::DrawReadout(QPainter& painter, const CanvasWidget& w) {
    if (w.nav_.mode != CanvasNavigationState::Mode::BrushAdjust) {
        return;
    }
    const BrushParams& params = w.brush_engine_.Params();
    const QString text = ReadoutText(params);
    const QSize text_size = QFontMetrics(painter.font()).size(Qt::TextSingleLine, text);
    QRect box(0, 0, text_size.width() + 2 * kReadoutPaddingX, text_size.height() + 2 * kReadoutPaddingY);

    // Logo abaixo do anel; com pincel maior que a tela, encosta na borda em vez de sumir.
    const int ring_radius = static_cast<int>(std::ceil(params.size * 0.5 * w.ViewportZoom()));
    const int max_left = std::max(kReadoutEdgeMarginPx, w.width() - box.width() - kReadoutEdgeMarginPx);
    const int max_top = std::max(kReadoutEdgeMarginPx, w.height() - box.height() - kReadoutEdgeMarginPx);
    box.moveLeft(std::clamp(w.nav_.start_pos.x() - box.width() / 2, kReadoutEdgeMarginPx, max_left));
    box.moveTop(std::clamp(w.nav_.start_pos.y() + ring_radius + kReadoutGapPx, kReadoutEdgeMarginPx, max_top));

    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(kReadoutBackgroundGray, kReadoutBackgroundGray, kReadoutBackgroundGray,
                            kReadoutBackgroundAlpha));
    painter.drawRoundedRect(box, kReadoutCornerRadius, kReadoutCornerRadius);
    painter.setPen(Qt::white);
    painter.drawText(box, Qt::AlignCenter, text);
    painter.restore();
}

} // namespace Draw
