#include "canvas_stroke_landing.hpp"
#include "canvas_auto_shape_redraw.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include "../gpu/gpu_dab_accelerator.hpp"
#include "../../core/base/logger.hpp"
#include "../../core/history/document_transaction.hpp"
#include <QCoreApplication>
#include <QEvent>
#include <algorithm>

namespace Draw {

namespace {

// Abaixo disto (16 MB) trazer tudo no próprio soltar custa poucos ms e o traço fecha na hora.
constexpr size_t kMinTilesToLand = 64;
// Com quase tudo já de volta ainda há o que recompor e mandar para a vista: acima disto, em passos.
constexpr size_t kMinTilesToRecompose = 256;
constexpr int kStepIntervalMs = 2;
// Quantos ladrilhos cada passo recompõe para a tela.
constexpr size_t kRecomposePerStep = 48;
// Uma placa que não responde não pode deixar o traço aberto para sempre: depois disto, espera por ela.
constexpr qint64 kLongestLandingMs = 2000;
constexpr double kNsPerMs = 1e6;

CanvasStrokeLanding* g_landing = nullptr;

} // namespace

bool CanvasStrokeLanding::Active(const CanvasWidget& widget) noexcept {
    return g_landing != nullptr && &g_landing->widget_ == &widget;
}

bool CanvasStrokeLanding::Start(CanvasWidget& widget, Vec2 end_pos, double release_ms) {
    const GpuDabAccelerator* accelerator = CanvasStrokeHandler::ResidentAccelerator(widget);
    if (g_landing != nullptr || accelerator == nullptr || !widget.isVisible() ||
        (accelerator->TilesAway() < kMinTilesToLand &&
         widget.pending_dirty_tiles_.Entries().size() < kMinTilesToRecompose)) {
        return false;
    }
    CanvasStrokeHandler::FinishEnginePath(widget);
    g_landing = new CanvasStrokeLanding(widget, end_pos, release_ms);
    return true;
}

CanvasStrokeLanding::CanvasStrokeLanding(CanvasWidget& widget, Vec2 end_pos, double release_ms)
    : QObject(&widget), widget_(widget), end_pos_(end_pos), release_ms_(release_ms) {
    // Toda transação avisa antes de alterar um documento: o traço que pousa nele termina antes.
    DocumentTransaction::SetBeforeMutationHook(&CanvasStrokeHandler::SettleStrokesOn);
    QCoreApplication::instance()->installEventFilter(this);
    clock_.start();
    timer_.setTimerType(Qt::PreciseTimer);
    timer_.setInterval(kStepIntervalMs);
    timer_.callOnTimeout(this, [this]() { Step(); });
    timer_.start();
}

CanvasStrokeLanding::~CanvasStrokeLanding() {
    if (g_landing == this) {
        g_landing = nullptr;
    }
}

void CanvasStrokeLanding::Step() {
    GpuDabAccelerator* accelerator = CanvasStrokeHandler::ResidentAccelerator(widget_);
    if (accelerator == nullptr || clock_.elapsed() > kLongestLandingMs) {
        Complete();
        return;
    }
    QElapsedTimer step;
    step.start();
    const size_t away = accelerator->LandStep();
    const size_t recomposed = CanvasRenderHandler::RecomposeLanded(widget_, *accelerator, kRecomposePerStep);
    worst_step_ms_ = std::max(worst_step_ms_, static_cast<double>(step.nsecsElapsed()) / kNsPerMs);
    if (away == 0 && recomposed == 0) {
        Complete();
    }
}

void CanvasStrokeLanding::Complete() {
    if (g_landing != this) {
        return;
    }
    g_landing = nullptr;   // daqui em diante é um traço comum sendo fechado
    timer_.stop();
    QCoreApplication::instance()->removeEventFilter(this);
    const qint64 landing_ms = clock_.elapsed();
    CanvasPointerHandler::CompleteStroke(widget_, end_pos_, release_ms_);
    LOG_DEBUG("GPU", "Pixels do traço de volta em {} ms sem parar a janela (pior passo {:.1f} ms); fechar o traço levou {} ms",
              landing_ms, worst_step_ms_, clock_.elapsed() - landing_ms);
    deleteLater();   // pode ter sido chamado de dentro do próprio filtro ou relógio
}

void CanvasStrokeLanding::FinishNow() {
    if (g_landing != nullptr) {
        g_landing->Complete();
    }
}

void CanvasStrokeLanding::FinishOn(const Canvas& canvas) {
    if (g_landing != nullptr && g_landing->widget_.GetCanvas().get() == &canvas) {
        g_landing->Complete();
    }
}

bool CanvasStrokeLanding::eventFilter(QObject* target, QEvent* event) {
    switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::TabletPress:
        case QEvent::TouchBegin:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::ShortcutOverride:
        case QEvent::Shortcut:
        case QEvent::Drop:
        case QEvent::Close:
        case QEvent::Quit:
            Complete();
            CanvasAutoShapeRedraw::SettleBefore(target, *event);   // o traço pode ter virado forma
            break;
        default:
            break;
    }
    return false;
}

} // namespace Draw
