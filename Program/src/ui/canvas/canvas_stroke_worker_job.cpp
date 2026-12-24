#include "canvas_stroke_worker.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QSinglePointEvent>
#include <QWidget>
#include <algorithm>

namespace Draw {

namespace {

constexpr const char* kJobObjectName = "draw_stroke_job";
// Espera a partir da qual o aviso aparece (pincelada rápida não pisca aviso).
constexpr int kNoticeDelayMs = 150;
// Revelação da tinta na tela: de quanto em quanto tempo sai um lote de ladrilhos.
constexpr int kRevealIntervalMs = 33;

// Tecla que só segura uma função (modificadoras e o Espaço da mão), incluída a consulta de atalho.
bool IsHoldKey(const QEvent& event) {
    if (event.type() != QEvent::KeyPress && event.type() != QEvent::KeyRelease &&
        event.type() != QEvent::ShortcutOverride) {
        return false;
    }
    const int key = static_cast<const QKeyEvent&>(event).key();
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta ||
           key == Qt::Key_AltGr || key == Qt::Key_Space;
}

// O widget está dentro de um painel de camadas (as operações de camada mexem no documento)?
bool InsideLayerPanel(const QWidget* widget) {
    for (const QWidget* at = widget; at; at = at->parentWidget()) {
        if (at->inherits("Draw::LayerPanelWidget")) {
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<CanvasStrokeJob*>& CanvasStrokeJob::All() {
    static std::vector<CanvasStrokeJob*> jobs;
    return jobs;
}

CanvasStrokeJob::~CanvasStrokeJob() {
    std::erase(All(), this);
    // A thread do trabalhador para aqui, antes de os membros deste objeto sumirem: um aviso a
    // caminho não pode encontrar um dono pela metade.
    worker.Stop();
}

bool CanvasStrokeJob::ConcernsShownDocument() const {
    return document && widget_.GetCanvas() == document;
}

CanvasStrokeJob::CanvasStrokeJob(CanvasWidget& widget) : QObject(&widget), widget_(widget) {
    setObjectName(QLatin1String(kJobObjectName));
    All().push_back(this);
    // Toda transação avisa antes de alterar um documento: a pincelada pendente nele termina antes.
    DocumentTransaction::SetBeforeMutationHook(&CanvasStrokeHandler::SettleStrokesOn);
    notice_timer.setSingleShot(true);
    notice_timer.setInterval(kNoticeDelayMs);
    notice_timer.callOnTimeout(this, [this]() {
        CanvasBusyOverlay* overlay = widget_.BusyOverlay();
        if (worker.HasPending() && !worker.StrokeOpen() && overlay && !overlay->IsBusy()) {
            overlay->ShowBusy(UiText::tr("Aplicando pincelada…"), BusySource::Stroke);
        }
    });
    reveal_timer.setInterval(kRevealIntervalMs);
    reveal_timer.callOnTimeout(this, [this]() { CanvasStrokeHandler::RevealWorkerTiles(widget_, false); });
    // Os avisos vêm da thread do trabalhador; mostrar e publicar acontecem na da janela.
    worker.SetCallbacks(
        [this]() {
            QMetaObject::invokeMethod(
                this, [this]() { CanvasStrokeHandler::ShowWorkerProgress(widget_); }, Qt::QueuedConnection);
        },
        [this]() {
            QMetaObject::invokeMethod(
                this, [this]() { CanvasStrokeHandler::PublishWorkerStroke(widget_); }, Qt::QueuedConnection);
        });
}

CanvasStrokeJob* CanvasStrokeJob::Find(const CanvasWidget& widget) {
    return static_cast<CanvasStrokeJob*>(
        widget.findChild<QObject*>(QLatin1String(kJobObjectName), Qt::FindDirectChildrenOnly));
}

CanvasStrokeJob& CanvasStrokeJob::Of(CanvasWidget& widget) {
    CanvasStrokeJob* job = Find(widget);
    return job ? *job : *new CanvasStrokeJob(widget);
}

void CanvasStrokeJob::Watch(bool on) {
    if (on == watching_) {
        return;
    }
    watching_ = on;
    if (on) {
        QCoreApplication::instance()->installEventFilter(this);
    } else {
        QCoreApplication::instance()->removeEventFilter(this);
    }
}

void CanvasStrokeJob::QueueReveal(uint64_t key) {
    reveal_for = widget_.GetCanvas().get();
    if (reveal_waiting.insert(key).second) {
        reveal.push_back(key);
    }
    if (!reveal_timer.isActive()) {
        reveal_timer.start();
    }
}

// Quanto `event` tem de esperar a pincelada pendente. Quem ALTERA o documento não precisa estar
// aqui: toda transação avisa antes (SettleStrokesOn). Aqui ficam os comandos que podem ler ou
// fechar o documento sem transação.
CanvasStrokeJob::Wait CanvasStrokeJob::WaitFor(const QObject* target, const QEvent& event) const {
    switch (event.type()) {
        case QEvent::KeyPress:
        case QEvent::ShortcutOverride:
        case QEvent::Shortcut:
            return IsHoldKey(event) ? Wait::No : Wait::Always;   // um atalho pode salvar, fechar, exportar
        case QEvent::Close:
        case QEvent::Quit:
            return Wait::Always;
        case QEvent::TabletPress:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            if (!target->isWidgetType()) {
                return Wait::No;   // nível da janela: decide quando chegar ao widget que recebe
            }
            const auto* receiver = static_cast<const QWidget*>(target);
            const auto& press = static_cast<const QSinglePointEvent&>(event);
            if (receiver == &widget_) {
                // Na folha quem decide é o canvas (ChainsWorkerStroke); o botão lateral da caneta
                // pode disparar um atalho.
                const bool side_button = event.type() == QEvent::TabletPress &&
                                         (press.buttons() & (Qt::RightButton | Qt::MiddleButton));
                return side_button ? Wait::Always : Wait::No;
            }
            if (receiver->inherits("QMenu") || receiver->inherits("QMenuBar")) {
                return Wait::Always;
            }
            return InsideLayerPanel(receiver) ? Wait::IfShownDocument : Wait::No;
        }
        default:
            return Wait::No;   // roda, vista, foco, arrasto de controle, temporizadores, repintura
    }
}

bool CanvasStrokeJob::eventFilter(QObject* target, QEvent* event) {
    if (!worker.HasPending() || publishing) {
        return false;
    }
    const Wait wait = WaitFor(target, *event);
    if (wait == Wait::Always) {
        CanvasStrokeHandler::SettleAllStrokes(widget_);
    } else if (wait == Wait::IfShownDocument) {
        CanvasStrokeHandler::SettlePendingStroke(widget_);
    }
    return false;
}

} // namespace Draw
