#include "canvas_widget.hpp"
#include "canvas_key_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_drop_handler.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_linework_handler.hpp"
#include "../../core/types.hpp"
#include <cmath>

namespace Draw {

namespace {

// Tempo parado a partir do qual o airbrush recebe um ponto repetido (= intervalo do catch-up).
constexpr qint64 kAirbrushIdleMs = 16;

} // namespace

CanvasWidget::CanvasWidget(
    std::shared_ptr<Canvas> canvas,
    BrushEngine& brush_engine,
    Renderer& renderer,
    QWidget* parent)
    : QWidget(parent),
      canvas_(canvas),
      brush_engine_(brush_engine),
      renderer_(renderer),
      history_manager_(std::make_shared<HistoryManager>()) {
    setAttribute(Qt::WA_AcceptTouchEvents, true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);

    catch_up_timer_.setTimerType(Qt::PreciseTimer);
    connect(&catch_up_timer_, &QTimer::timeout, this, &CanvasWidget::OnCatchUpTimer);
    perf_monitor_.Attach(this);

    selection_launcher_ = new SelectionLauncherWidget(this);
    CanvasSelectionHandler::ConnectLauncher(*this, *selection_launcher_);

    busy_overlay_ = new CanvasBusyOverlay(this);

    RecompositeAll();
    UpdateCursorShape();
}

void CanvasWidget::SetCanvas(
    std::shared_ptr<Canvas> canvas,
    std::shared_ptr<HistoryManager> history) {
    if (transform_tool_.IsActive() && canvas_) {
        transform_tool_.Cancel(*canvas_);
    }
    CanvasLineworkHandler::Cancel(*this);   // transação aberta aponta para o canvas antigo
    canvas_ = canvas;
    selection_tool_.Clear();
    crop_tool_.Clear();
    is_gradient_dragging_ = false;
    if (history) {
        history_manager_ = history;
    } else if (history_manager_) {
        history_manager_->Clear();
    } else {
        history_manager_ = std::make_shared<HistoryManager>();
    }
    RecompositeAll();
    UpdateCursorShape();
    update();
}

void CanvasWidget::OnCatchUpTimer() {
    if (!brush_engine_.IsInStroke()) {
        catch_up_timer_.stop();
        return;
    }
    InjectAirbrushInput();
    const bool stepped = brush_engine_.StepCatchUp(*canvas_);
    // Draw Coop: TODO tique vai para a sala, mesmo sem passo — o tique avanca o relogio do
    // estabilizador; omitido, o proximo ponto teria outro dt no Host e o traco mudaria ao soltar.
    // No Host, UpdateStroke(ultimo ponto cru) equivale exatamente a StepCatchUp.
    if (coop_stroke_layer_id_ >= 0 && coop_hooks_.stroke_point) {
        coop_hooks_.stroke_point(coop_last_raw_point_);
    }
    if (stepped) {
        pending_dirty_tiles_.MarkRects(brush_engine_.LastDirtyTiles(), brush_engine_.LastDirtyTileRects());
        const QRect dirty_screen = MapCanvasRectToScreen(brush_engine_.LastDirtyRect());
        if (!dirty_screen.isEmpty()) {
            update(dirty_screen);
        } else {
            update();
        }
        emit strokeUpdated();
    }
    if (!brush_engine_.HasPendingCatchUp() && !brush_engine_.Params().airbrush) {
        catch_up_timer_.stop();
    }
}

// F19: com o mouse parado não chegam eventos, e o airbrush do motor só anda com o tempo dos eventos.
// Repete o último ponto cru com o timestamp avançado pelo tempo parado, pelo caminho normal de
// entrada: a gravação e o coop recebem o ponto, então o replay continua reproduzível (I8).
void CanvasWidget::InjectAirbrushInput() {
    if (!brush_engine_.Params().airbrush || !last_stroke_input_clock_.isValid()) return;
    const qint64 idle_ms = last_stroke_input_clock_.elapsed();
    if (idle_ms < kAirbrushIdleMs) return;
    const StrokeInputSample sample = last_stroke_input_;
    ProcessStrokeInput(sample.screen_pos, sample.pressure, sample.tilt, sample.azimuth,
                       sample.timestamp + static_cast<double>(idle_ms));
}

void CanvasWidget::SetActiveTool(ToolId id) noexcept {
    if (transform_tool_.IsActive()) {
        CanvasSelectionHandler::ConfirmTransform(*this);
    }
    CanvasLineworkHandler::Cancel(*this);
    active_tool_id_ = id;
    crop_tool_.Clear();
    selection_tool_.Clear();
    is_gradient_dragging_ = false;
    UpdateCursorShape();
    update();
}

void CanvasWidget::enterEvent(QEnterEvent* ev) {
    if (!hasFocus() && (!focusWidget() || !focusWidget()->inherits("QLineEdit"))) {
        setFocus(Qt::MouseFocusReason);
    }
    UpdateCursorShape();
    QWidget::enterEvent(ev);
}

void CanvasWidget::leaveEvent(QEvent* ev) {
    unsetCursor();
    update();
    QWidget::leaveEvent(ev);
}

void CanvasWidget::focusOutEvent(QFocusEvent* ev) {
    // Foco perdido no meio do traço (outra janela ativada, mouse sem fio reconectando): o evento
    // de soltar pode não voltar para este widget. Encerra pelo caminho normal de fim de traço.
    CanvasPointerHandler::EndStrokeNow(*this);
    is_space_held_ = false;
    is_shift_held_ = false;
    is_ctrl_held_ = false;
    is_panning_ = false;
    active_nav_mode_ = NavMode::None;
    UpdateCursorShape();
    QWidget::focusOutEvent(ev);
}

void CanvasWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    ClampPan();
    // A viewport mudou de tamanho: o cache tem outra dimensão e o conteúdo é
    // outro. EnsureImage já descarta; Invalidate documenta a intenção.
    viewport_cache_.Invalidate();
    NotifyViewportChanged();
    if (busy_overlay_) {
        busy_overlay_->UpdatePosition(width(), height());
    }
}

void CanvasWidget::keyPressEvent(QKeyEvent* event) {
    if (CanvasKeyHandler::HandleKeyPress(*this, event)) {
        return;
    }
    QWidget::keyPressEvent(event);
}

void CanvasWidget::keyReleaseEvent(QKeyEvent* event) {
    if (CanvasKeyHandler::HandleKeyRelease(*this, event)) {
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (transform_tool_.IsActive()) {
            CanvasSelectionHandler::ConfirmTransform(*this);
            event->accept();
            return;
        }
        if (active_tool_id_ == ToolId::Crop) {
            ExecuteCrop();
            event->accept();
            return;
        }
        if (CanvasLineworkHandler::HandleDoubleClick(*this)) {
            event->accept();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void CanvasWidget::paintEvent(QPaintEvent* event) {
    CanvasRenderHandler::Paint(*this, event);
}

void CanvasWidget::tabletEvent(QTabletEvent* event) {
    CanvasPointerHandler::HandleTabletEvent(*this, event);
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    CanvasPointerHandler::HandleMousePress(*this, event);
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    CanvasPointerHandler::HandleMouseMove(*this, event);
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    CanvasPointerHandler::HandleMouseRelease(*this, event);
}

void CanvasWidget::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier) {
        // Ctrl + Wheel: Rotação da tela mantendo o cursor/caneta como pivô
        const double delta_deg = (static_cast<double>(event->angleDelta().y()) / 120.0) * 5.0;
        const double cur_deg = RadToDeg(view_state_.rotation_rad);
        SetRotationDegreesAt(static_cast<float>(cur_deg + delta_deg), event->position());
        event->accept();
        return;
    }

    const double factor = std::pow(1.15, (event->angleDelta().y() / 8.0) / 15.0);
    SetZoomAt(static_cast<float>(view_state_.zoom * factor), event->position());
    event->accept();
}

void CanvasWidget::dragEnterEvent(QDragEnterEvent* event) {
    CanvasDropHandler::HandleDragEnter(*this, event);
}

void CanvasWidget::dragMoveEvent(QDragMoveEvent* event) {
    CanvasDropHandler::HandleDragMove(*this, event);
}

void CanvasWidget::dropEvent(QDropEvent* event) {
    CanvasDropHandler::HandleDrop(*this, event);
}

void CanvasWidget::ShowBusyOverlay(const QString& text) {
    if (busy_overlay_) {
        busy_overlay_->ShowBusy(text);
    }
}

void CanvasWidget::HideBusyOverlay() {
    if (busy_overlay_) {
        busy_overlay_->HideBusy();
    }
}

bool CanvasWidget::IsBusy() const noexcept {
    return busy_overlay_ ? busy_overlay_->IsBusy() : false;
}

} // namespace Draw
