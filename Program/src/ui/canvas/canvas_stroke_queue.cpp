#include "canvas_stroke_queue.hpp"
#include "canvas_auto_shape_redraw.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSinglePointEvent>

namespace Draw {

namespace {

constexpr const char* kQueueObjectName = "draw_stroke_queue";
constexpr const char* kQueueEnv = "DRAW_STROKE_QUEUE";
constexpr double kNsPerMs = 1e6;

bool QueueEnabled() {
    static const bool enabled = qgetenv(kQueueEnv) != "0";
    return enabled;
}

bool IsDeferrable(QEvent::Type type) noexcept {
    return type == QEvent::TabletMove || type == QEvent::TabletRelease || type == QEvent::MouseMove ||
           type == QEvent::MouseButtonRelease;
}

// O traço em andamento está atrasando a tela: há pintura esperando para aparecer há mais de um
// orçamento, ou o último passo sozinho já custou mais que isso.
bool StrokeIsBehind(const CanvasWidget& widget) {
    const CanvasPerfMonitor& perf = widget.PerfMonitor();
    return perf.UnshownWorkMs() >= kStrokeQueueBudgetMs || perf.LastDabMs() >= kStrokeQueueBudgetMs;
}

} // namespace

CanvasStrokeQueue::CanvasStrokeQueue(CanvasWidget& widget) : QObject(&widget), widget_(widget) {
    setObjectName(QLatin1String(kQueueObjectName));
    pump_.setSingleShot(true);
    pump_.setInterval(0);
    pump_.callOnTimeout(this, [this]() { Process(kStrokeQueueBudgetMs); });
}

CanvasStrokeQueue* CanvasStrokeQueue::Find(const CanvasWidget& widget) {
    return static_cast<CanvasStrokeQueue*>(
        widget.findChild<QObject*>(QLatin1String(kQueueObjectName), Qt::FindDirectChildrenOnly));
}

bool CanvasStrokeQueue::EnabledFor(const CanvasWidget& widget) {
    return QueueEnabled() && widget.GetInputSettings().stroke_queue;
}

size_t CanvasStrokeQueue::PendingCount(const CanvasWidget& widget) {
    const CanvasStrokeQueue* queue = Find(widget);
    return queue ? queue->items_.size() : 0;
}

std::optional<QPointF> CanvasStrokeQueue::LiveCursor(const CanvasWidget& widget) {
    const CanvasStrokeQueue* queue = Find(widget);
    if (!queue || !queue->has_live_cursor_) {
        return std::nullopt;
    }
    return queue->live_cursor_;
}

void CanvasStrokeQueue::FollowCursor(const QEvent& event) {
    if (event.type() != QEvent::MouseMove && event.type() != QEvent::TabletMove) {
        return;
    }
    const QPointF position = static_cast<const QSinglePointEvent&>(event).position();
    const QRect ring = widget_.CalculateCursorScreenRect(position.toPoint());
    const QRect before =
        has_live_cursor_ ? live_ring_rect_ : CanvasStrokeHandler::CursorRingScreenRectNow(widget_);
    live_cursor_ = position;
    live_ring_rect_ = ring;
    has_live_cursor_ = true;
    widget_.update(QRegion(before) + ring);
}

void CanvasStrokeQueue::ReleaseCursor() {
    if (!has_live_cursor_) {
        return;
    }
    has_live_cursor_ = false;
    widget_.update(QRegion(live_ring_rect_) + CanvasStrokeHandler::CursorRingScreenRectNow(widget_));
}

bool CanvasStrokeQueue::Defer(CanvasWidget& widget, QEvent* event, bool in_stroke) {
    if (!event->spontaneous() || !IsDeferrable(event->type()) || !QueueEnabled()) {
        return false;
    }
    CanvasStrokeQueue* queue = Find(widget);
    if (queue && queue->replaying_event_ == event) {
        return false;   // é a vez dele: segue pelo caminho normal
    }
    const bool has_queue = queue && (!queue->items_.empty() || queue->running_ > 0);
    if (widget.CoopInSession()) {
        if (has_queue) {
            queue->Process(kStrokeNoBudget);   // a sala começou com fila pendente: ela não cresce mais
        }
        return false;
    }
    // Uma fila só começa com a opção das Preferências ligada; a que já existe é pintada até o fim.
    const bool may_start = in_stroke && EnabledFor(widget) && StrokeIsBehind(widget);
    if (!has_queue && !may_start) {
        return false;
    }
    if (!queue) {
        queue = new CanvasStrokeQueue(widget);
    }
    queue->Push(Item(event->clone()));
    queue->FollowCursor(*event);
    event->accept();
    return true;
}

bool CanvasStrokeQueue::SwallowTick(const CanvasWidget& widget) {
    const CanvasStrokeQueue* queue = Find(widget);
    return queue && !queue->items_.empty();
}

void CanvasStrokeQueue::Flush(CanvasWidget& widget) {
    CanvasStrokeQueue* queue = Find(widget);
    // Chamado de dentro de um item (o soltar guardado troca a ferramenta, por exemplo), não há o
    // que esperar: o que está na fila veio DEPOIS dele e não pode passar na frente.
    if (queue && queue->running_ == 0 && !queue->items_.empty()) {
        queue->Process(kStrokeNoBudget);
    }
}

void CanvasStrokeQueue::Push(Item item) {
    items_.push_back(std::move(item));
    if (!filtering_) {
        QCoreApplication::instance()->installEventFilter(this);
        filtering_ = true;
    }
    if (!pump_.isActive()) {
        pump_.start();
    }
}

void CanvasStrokeQueue::Process(double budget_ms) {
    QElapsedTimer clock;
    clock.start();
    while (!items_.empty()) {
        Item item = std::move(items_.front());
        items_.pop_front();
        Run(item);
        if (budget_ms >= 0 && static_cast<double>(clock.nsecsElapsed()) / kNsPerMs >= budget_ms) {
            break;
        }
    }
    if (!items_.empty()) {
        if (!pump_.isActive()) {
            pump_.start();
        }
        return;
    }
    pump_.stop();
    ReleaseCursor();
    if (filtering_) {
        QCoreApplication::instance()->removeEventFilter(this);
        filtering_ = false;
    }
}

void CanvasStrokeQueue::Run(Item& item) {
    ++running_;
    const QEvent* outer = replaying_event_;
    replaying_event_ = item.get();
    QObject& target = widget_;
    target.event(item.get());   // o mesmo caminho de um evento entregue pelo Qt
    replaying_event_ = outer;
    --running_;
}

bool CanvasStrokeQueue::IsOtherInput(const CanvasWidget& widget, const QObject* target,
                                     const QEvent& event) {
    switch (event.type()) {
        case QEvent::MouseMove:
        case QEvent::TabletMove:
        case QEvent::MouseButtonRelease:
        case QEvent::TabletRelease: {
            // No canvas, entram na fila. Em outro widget: soltar ou arrastar com botão é uma ação
            // (soltar um controle, arrastar um slider); passar por cima sem botão não é.
            if (!target->isWidgetType() || target == &widget) {
                return false;
            }
            const bool is_release =
                event.type() == QEvent::MouseButtonRelease || event.type() == QEvent::TabletRelease;
            return is_release || static_cast<const QSinglePointEvent&>(event).buttons() != Qt::NoButton;
        }
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::NonClientAreaMouseButtonPress:
        case QEvent::TabletPress:
        case QEvent::Wheel:
        case QEvent::NativeGesture:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::ShortcutOverride:
        case QEvent::Shortcut:
        case QEvent::ContextMenu:
        case QEvent::InputMethod:
        case QEvent::DragEnter:
        case QEvent::DragMove:
        case QEvent::DragLeave:
        case QEvent::Drop:
        case QEvent::Close:
        case QEvent::Quit:
            return true;
        // A interface gera estes sozinha o tempo todo (o rodapé muda de tamanho ao mostrar as
        // coordenadas): só contam os do próprio canvas, que mudam a vista ou encerram o traço.
        case QEvent::FocusOut:
        case QEvent::Resize:
            return target == &widget;
        case QEvent::Hide:
            return target == &widget || target == widget.window();
        default:
            return false;   // repintura, temporizadores, arrumação da interface: a fila continua
    }
}

bool CanvasStrokeQueue::eventFilter(QObject* target, QEvent* event) {
    if (items_.empty()) {
        return false;
    }
    // Evento gerado por um item em execução (o próprio traço mexendo em foco, por exemplo) não
    // é entrada nova: esvaziar a fila aqui passaria os itens seguintes na frente do atual.
    if (running_ > 0 && !event->spontaneous()) {
        return false;
    }
    if (IsOtherInput(widget_, target, *event)) {
        Process(kStrokeNoBudget);
        CanvasAutoShapeRedraw::SettleBefore(target, *event);   // o soltar guardado pode ter virado forma
    }
    return false;
}

} // namespace Draw
