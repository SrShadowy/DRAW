#include "canvas_auto_shape_redraw.hpp"
#include "../theme/live_theme.hpp"
#include "canvas_widget.hpp"
#include "canvas_gpu_surface.hpp"
#include "canvas_input_filter.hpp"
#include "../common/windows_ink_feedback.hpp"
#include "canvas_key_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_drop_handler.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_stroke_present.hpp"
#include "canvas_stroke_queue.hpp"
#include "canvas_linework_handler.hpp"
#include "../../core/base/types.hpp"
#include <cmath>

namespace Draw {

namespace {

// Tempo parado a partir do qual o airbrush recebe um ponto repetido (= intervalo do catch-up).
constexpr qint64 kAirbrushIdleMs = 16;

// Clique com o direito: até esta distância (pixels de tela) conta como clique e abre o menu do
// canvas no soltar; acima disso o gesto é arrasto e o menu não abre.
constexpr int kContextClickSlopPx = 4;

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

    gpu_surface_ = CanvasGpuSurface::CreateFor(*this);   // antes das outras filhas: fica embaixo delas
    LiveTheme::OnChange(*this, [this]() {   // o fundo em volta da folha está pintado na imagem da vista
        viewport_cache_.Invalidate();
        update();
    });
    selection_launcher_ = new SelectionLauncherWidget(this);
    CanvasSelectionHandler::ConnectLauncher(*this, *selection_launcher_);

    busy_overlay_ = new CanvasBusyOverlay(this);

    RecompositeAll();
    UpdateCursorShape();
}

CanvasWidget::~CanvasWidget() {
    CanvasAutoShapeRedraw::Abandon(*this);
}

void CanvasWidget::SetCanvas(
    std::shared_ptr<Canvas> canvas,
    std::shared_ptr<HistoryManager> history) {
    // O traço aberto fecha aqui; a pincelada em segundo plano segue no documento em que começou.
    CanvasStrokeHandler::ReleaseOpenStroke(*this);
    if (transform_tool_.IsActive() && canvas_) {
        transform_tool_.Cancel(*canvas_);
    }
    CanvasLineworkHandler::Cancel(*this);   // transação aberta aponta para o canvas antigo
    CanvasLiquifyHandler::Apply(*this);     // F22: a sessão aberta vira o passo dela no documento antigo
    CanvasSheetGuideHandler::CancelDrag(*this);
    canvas_ = canvas;
    selection_tool_.Clear();
    crop_tool_.Clear();
    gradient_.is_dragging = false;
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
    emit sheetGuidesChanged();   // cada documento tem as suas
}

void CanvasWidget::OnCatchUpTimer() {
    if (CanvasStrokeQueue::SwallowTick(*this)) return;   // a caneta já andou: vale o movimento guardado
    if (CanvasStrokeHandler::TickWorkerStroke(*this)) return;   // pincelada em segundo plano
    if (!brush_engine_.IsInStroke()) {
        catch_up_timer_.stop();
        return;
    }
    InjectAirbrushInput();
    const StrokePresentScope present(*this, brush_engine_);
    const bool stepped = brush_engine_.StepCatchUp(*canvas_);
    CanvasSymmetryHandler::StepCatchUp(*this);   // F41e: as cópias alcançam junto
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
    if (!brush_engine_.Params().airbrush || !stroke_input_.since_last.isValid()) return;
    const qint64 idle_ms = stroke_input_.since_last.elapsed();
    if (idle_ms < kAirbrushIdleMs) return;
    const StrokeInputSample sample = stroke_input_.last;
    ProcessStrokeInput(sample.screen_pos, sample.pressure, sample.tilt, sample.azimuth,
                       sample.timestamp + static_cast<double>(idle_ms));
}

void CanvasWidget::SetActiveTool(ToolId id) noexcept {
    CanvasStrokeHandler::ReleaseOpenStroke(*this);
    if (transform_tool_.IsActive()) {
        CanvasSelectionHandler::ConfirmTransform(*this);
    }
    CanvasLineworkHandler::Cancel(*this);
    if (id != ToolId::Liquify) {
        CanvasLiquifyHandler::Apply(*this);   // F22: sair da ferramenta aplica a sessão
    }
    CanvasShapeHandler::Cancel(*this);
    active_tool_id_ = id;
    crop_tool_.Clear();
    selection_tool_.Clear();
    gradient_.is_dragging = false;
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
    CanvasEyedropperHandler::PointerLeft(*this);
    update();
    QWidget::leaveEvent(ev);
}

void CanvasWidget::focusOutEvent(QFocusEvent* ev) {
    // Foco perdido no meio do traço (outra janela ativada, mouse sem fio reconectando): o evento
    // de soltar pode não voltar para este widget. Encerra pelo caminho normal de fim de traço.
    CanvasPointerHandler::EndStrokeNow(*this);
    CanvasLiquifyHandler::EndGesture(*this);
    CanvasShapeHandler::Cancel(*this);
    held_keys_.space = false;
    held_keys_.shift = false;
    held_keys_.ctrl = false;
    held_keys_.alt = false;
    nav_.is_panning = false;
    nav_.mode = CanvasNavigationState::Mode::None;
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
    if (ShouldIgnoreMouse(*event, tablet_seen_)) {
        event->accept();
        return;
    }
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
        if (CanvasLineworkHandler::HandleDoubleClick(*this, event->modifiers())) {
            event->accept();
            return;
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool CanvasWidget::ModifierHeld(ModifierFunction function, Qt::KeyboardModifiers event_mods) const noexcept {
    switch (input_settings_.KeyOf(function)) {
        case ModifierKey::None:
            return false;
        case ModifierKey::Shift:
            return held_keys_.shift || (event_mods & Qt::ShiftModifier);
        case ModifierKey::Ctrl:
            return held_keys_.ctrl || (event_mods & Qt::ControlModifier);
        case ModifierKey::Alt:
            return held_keys_.alt || (event_mods & Qt::AltModifier);
        case ModifierKey::Space:
            return held_keys_.space;
    }
    return false;
}

bool CanvasWidget::TempEyedropperHeld(Qt::KeyboardModifiers event_mods) const noexcept {
    if (!ModifierHeld(ModifierFunction::TempEyedropper, event_mods)) {
        return false;
    }
    const ModifierKey key = input_settings_.KeyOf(ModifierFunction::TempEyedropper);
    const auto shares = [this, key](ModifierFunction function) {
        return input_settings_.KeyOf(function) == key;
    };
    if (IsTransformActive() &&
        (shares(ModifierFunction::TransformKeepAspect) || shares(ModifierFunction::TransformDistort))) {
        return false;
    }
    if (IsSelectionTool(active_tool_id_) &&
        (shares(ModifierFunction::SelectionAdd) || shares(ModifierFunction::SelectionSubtract))) {
        return false;
    }
    return true;
}

bool CanvasWidget::event(QEvent* event) {
    InputDiagnostics::Log(event);   // F45a: só com DRAW_INPUT_LOG=1
    // F45b: dedo e palma (Windows Ink) não pintam. Aceitar o toque impede o Qt de convertê-lo em
    // clique de mouse; nada mais o usa no canvas.
    if (IsTouchEvent(event->type())) {
        event->accept();
        return true;
    }
    if (event->type() == QEvent::TabletMove) {
        context_click_.pen_moving = true;   // aqui: pairando, o Qt não chama tabletEvent
    }
    if (event->type() == QEvent::Show) {
        DisableWindowsInkFeedback(this);   // F45c; a janela muda ao flutuar o canvas
    }
    return QWidget::event(event);
}

void CanvasWidget::paintEvent(QPaintEvent* event) {
    if (gpu_surface_) return;   // F64b: quem pinta é a filha que cobre o canvas
    CanvasRenderHandler::Paint(*this, event, *this);
}

void CanvasWidget::tabletEvent(QTabletEvent* event) {
    if (CanvasStrokeQueue::Defer(*this, event, CanvasStrokeHandler::PenInStroke(*this))) return;
    tablet_seen_ = true;
    if (event->type() == QEvent::TabletPress) {
        context_click_.cancelled = true;   // a ponta encostou com o botão apertado: é traço, não clique
    }
    CanvasPointerHandler::HandleTabletEvent(*this, event);
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) {
        context_click_ = {};
        context_click_.pos = event->position().toPoint();
        // Clique nascido dentro de um traço ou vindo de cópia de caneta não vira menu no soltar.
        context_click_.cancelled =
            brush_engine_.IsInStroke() || ShouldIgnoreMouse(*event, tablet_seen_);
    }
    CanvasPointerHandler::HandleMousePress(*this, event);
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event) {
    // O menu do canvas abre no soltar do botão direito (mouseReleaseEvent), que sabe distinguir
    // clique de arrasto e de caneta. Aqui só se engole o evento da plataforma: sem isto ele subiria
    // para a janela e, em algumas plataformas, abriria um segundo menu.
    event->accept();
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    if (CanvasStrokeQueue::Defer(*this, event, CanvasStrokeHandler::PenInStroke(*this))) return;
    if ((event->buttons() & Qt::RightButton) &&
        (event->position().toPoint() - context_click_.pos).manhattanLength() > kContextClickSlopPx) {
        context_click_.dragged = true;   // arrastar com o direito não é clique
    }
    CanvasPointerHandler::HandleMouseMove(*this, event);
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (CanvasStrokeQueue::Defer(*this, event, CanvasStrokeHandler::PenInStroke(*this))) return;
    // Botão direito solto sem arrastar = menu de contexto do canvas (a folha, não a vista). Com um
    // traço aberto o clique não abre menu: o botão direito também é o botão inferior da caneta.
    const bool open_context_menu = event->button() == Qt::RightButton && context_click_.IsClick() &&
                                   !brush_engine_.IsInStroke() &&
                                   !ShouldIgnoreMouse(*event, tablet_seen_);
    context_click_ = {};
    CanvasPointerHandler::HandleMouseRelease(*this, event);
    if (open_context_menu) {
        emit canvasContextMenuRequested(event->globalPosition().toPoint());
    }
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
