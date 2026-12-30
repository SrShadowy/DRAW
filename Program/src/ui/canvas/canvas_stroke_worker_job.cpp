#include "canvas_stroke_worker.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include "../layers/layer_list_widgets.hpp"
#include "../shortcuts/keymap_manager.hpp"
#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QShortcutEvent>
#include <QSinglePointEvent>
#include <QWidget>
#include <QWindow>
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

// Aperto que só escolhe uma camada: no corpo da linha (nome, miniatura) ou no botão da camada ativa. Os
// outros botões da linha alteram a camada.
bool PicksLayer(const QWidget* receiver, const QSinglePointEvent& press) {
    if (press.button() != Qt::LeftButton || press.type() == QEvent::MouseButtonDblClick) {
        return false;   // botão direito abre o menu da camada; o duplo clique renomeia
    }
    const bool is_button = receiver->inherits("QAbstractButton");
    for (const QWidget* at = receiver; at; at = at->parentWidget()) {
        if (const auto* row = dynamic_cast<const LayerRowWidget*>(at)) {
            return !is_button || receiver == row->pen_btn;
        }
    }
    return false;
}

// Menu, lista suspensa ou dica: fecha sozinho a toda hora, e não leva documento nenhum junto.
bool IsPassingWindow(const QObject* target) {
    Qt::WindowFlags type;
    if (const auto* window = qobject_cast<const QWindow*>(target)) {
        type = window->type();
    } else if (target->isWidgetType()) {
        type = static_cast<const QWidget*>(target)->windowType();
    }
    return type == Qt::Popup || type == Qt::ToolTip;
}

// Tecla que só anda pelo menu aberto ou o fecha.
bool IsMenuNavigation(const QObject* target, const QKeyEvent& event) {
    if (!target->inherits("QMenu") && !target->inherits("QMenuBar")) {
        return false;
    }
    const int key = event.key();
    return key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_Left || key == Qt::Key_Right ||
           key == Qt::Key_Escape;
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
        case QEvent::ShortcutOverride: {
            const auto& key = static_cast<const QKeyEvent&>(event);
            if (IsHoldKey(event) || IsMenuNavigation(target, key)) {
                return Wait::No;
            }
            // Na dúvida espera: um atalho pode salvar, fechar, exportar.
            return KeymapManager::KeyLeavesDocumentAlone(widget_, key) ? Wait::CloseStroke : Wait::Always;
        }
        case QEvent::Shortcut: {
            const QKeySequence& keys = static_cast<const QShortcutEvent&>(event).key();
            const QKeyCombination combo = keys.isEmpty() ? QKeyCombination() : keys[0];
            const QKeyEvent key(QEvent::KeyPress, combo.key(), combo.keyboardModifiers());
            return KeymapManager::KeyLeavesDocumentAlone(widget_, key) ? Wait::CloseStroke : Wait::Always;
        }
        case QEvent::Close:
            return IsPassingWindow(target) ? Wait::No : Wait::Always;
        case QEvent::Quit:
        case QEvent::Drop:   // camada arrastada, imagem ou arquivo solto na janela
            return Wait::Always;
        case QEvent::MouseButtonRelease: {
            // É ao soltar que o item do menu dispara; abrir menu e submenu não mexe em nada.
            const auto* menu = qobject_cast<const QMenu*>(target);
            const QAction* item = menu ? menu->actionAt(static_cast<const QMouseEvent&>(event).position().toPoint())
                                       : nullptr;
            if (!item || item->menu() || item->isSeparator()) {
                return Wait::No;
            }
            return KeymapManager::ItemLeavesDocumentAlone(widget_, item) ? Wait::CloseStroke : Wait::Always;
        }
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
            if (!InsideLayerPanel(receiver)) {
                return Wait::No;
            }
            return PicksLayer(receiver, press) ? Wait::CloseStroke : Wait::IfShownDocument;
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
    } else if (wait == Wait::CloseStroke) {
        CanvasStrokeHandler::ReleaseOpenStroke(widget_);
    }
    return false;
}

void CanvasStrokeJob::WaitShowingNotice() {
    if (worker.WaitAllFinishedFor(kNoticeDelayMs)) {
        return;
    }
    if (CanvasBusyOverlay* overlay = widget_.BusyOverlay(); overlay && !overlay->IsBusy()) {
        overlay->ShowBusy(UiText::tr("Aplicando pincelada…"), BusySource::Stroke);
        overlay->repaint();   // já: a janela só volta a pintar quando a pincelada acabar
    }
    worker.WaitAllFinished();
}

} // namespace Draw
