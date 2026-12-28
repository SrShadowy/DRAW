// F35 — retomar depois de queda, PELA INTERFACE: duas janelas do DRAW no mesmo processo. A convidada
// cai, pinta fora do ar e volta; depois cai de novo com um traço em andamento e a volta precisa
// recarregar o documento inteiro na mesma aba.
#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"
#include "../src/net/coop_client.hpp"
#include "../src/net/coop_host.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/dialogs/new_canvas_dialog.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabBar>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTimer>
#include <cassert>
#include <functional>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWaitMs = 10000;
constexpr int kModalPollMs = 20;
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition, int timeout_ms = kWaitMs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeout_ms) {
            return false;
        }
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

QAction* FindAction(QMenuBar* bar, const QString& menu_title, const QString& text) {
    for (QAction* top : bar->actions()) {
        if (top->menu() && top->text() == menu_title) {
            for (QAction* act : top->menu()->actions()) {
                if (act->text() == text) {
                    return act;
                }
            }
        }
    }
    return nullptr;
}

// Responde aos diálogos de criar/entrar na sala como um usuário, e fecha o de endereços.
void AutoRespondModals(uint16_t port, const QString& nick) {
    auto* timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, [timer, port, nick]() {
        QWidget* modal = QApplication::activeModalWidget();
        if (auto* rooms = qobject_cast<CoopRoomsDialog*>(modal)) {
            rooms->findChild<QLineEdit*>("editNick")->setText(nick);
            const bool creating = rooms->WantsToCreate();
            if (creating) {
                rooms->findChild<QComboBox*>("comboWhere")->setCurrentIndex(1);   // por IP
                rooms->findChild<QLineEdit*>("editCreatePassword")->setText(kPassword);
                rooms->findChild<QSpinBox*>("spinPort")->setValue(port);
            } else {
                rooms->findChild<QTabWidget*>("tabs")->setCurrentIndex(static_cast<int>(CoopRoomsDialog::Page::Address));
                rooms->findChild<QLineEdit*>("editAddress")->setText(QString("127.0.0.1:%1").arg(port));
                rooms->findChild<QLineEdit*>("editJoinPassword")->setText(kPassword);
                // Entrar nao abre outro dialogo: parar aqui, senao o temporizador responde os proximos.
                timer->stop();
                timer->deleteLater();
            }
            rooms->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        } else if (auto* other = qobject_cast<QDialog*>(modal)) {
            other->reject();   // "Endereços da sala"
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start(kModalPollMs);
}

uint64_t HashCanvas(const Canvas& canvas) {
    return TestHash::HashCanvasPixels(canvas);
}

void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

constexpr int kStrokeMoves = 10;
const QPointF kStrokeStep(10.0, 5.0);

void BeginStroke(CanvasWidget& widget, QPointF start) {
    Mouse(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
    for (int i = 1; i <= kStrokeMoves; ++i) {
        Mouse(widget, QEvent::MouseMove, start + kStrokeStep * i, Qt::LeftButton);
    }
}

void DrawStroke(CanvasWidget& widget, QPointF start) {
    BeginStroke(widget, start);
    Mouse(widget, QEvent::MouseButtonRelease, start + kStrokeStep * kStrokeMoves, Qt::NoButton);
    QApplication::processEvents();
}

} // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_home.path().toUtf8());
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);
    QTcpServer port_probe;
    const bool probed = port_probe.listen(QHostAddress::Any, 0);
    assert(probed);
    (void)probed;
    const uint16_t port = port_probe.serverPort();
    port_probe.close();

    StartMain host_window;
    host_window.resize(1100, 750);
    host_window.show();
    StartMain guest_window;
    guest_window.resize(1100, 750);
    guest_window.show();
    QApplication::processEvents();
    const auto host_doc = host_window.ActiveCanvas();

    std::cout << "[1] Sala criada e convidada dentro, com a própria camada..." << std::endl;
    AutoRespondModals(port, "Anfitriao");
    QAction* create = FindAction(host_window.menuBar(), "&Conexão", "&Criar sala...");
    assert(create && create->isEnabled());
    create->trigger();
    assert(WaitUntil([&]() { return !create->isEnabled(); }));
    AutoRespondModals(port, "Bia");
    FindAction(guest_window.menuBar(), "&Conexão", "&Entrar em sala...")->trigger();
    auto* guest_tabs = guest_window.findChild<QTabBar*>("DocTabBar");
    assert(WaitUntil([&]() {
        const auto doc = guest_window.ActiveCanvas();
        const auto& hooks = guest_window.GetLayerPanelWidget()->CoopHooks();
        return doc && doc != host_doc && guest_tabs &&
               guest_tabs->tabText(guest_tabs->currentIndex()).contains("Sala:") &&
               hooks.in_session && hooks.in_session();
    }));
    const auto guest_doc = guest_window.ActiveCanvas();
    auto* client = guest_window.findChild<Coop::CoopClient*>();
    auto* host = host_window.findChild<Coop::CoopHost*>();
    assert(client && host);
    CanvasWidget& guest_canvas = *guest_window.GetCanvasWidget();
    CanvasWidget& host_canvas = *host_window.GetCanvasWidget();
    const auto same_doc = [&]() {
        return host_doc->LayerCount() == guest_doc->LayerCount() &&
               HashCanvas(*host_doc) == HashCanvas(*guest_doc);
    };
    const auto settled = [&]() {
        return !client->IsReconnecting() && client->IsActive() && client->PendingResendFrames() == 0;
    };
    const size_t layers_before = host_doc->LayerCount();
    guest_window.GetLayerPanelWidget()->OnNewLayerClicked();
    assert(WaitUntil([&]() { return host_doc->LayerCount() == layers_before + 1 &&
                                    guest_doc->LayerCount() == layers_before + 1; }));
    const int guest_layer = guest_doc->ActiveLayer()->Id();
    const uint16_t guest_id = client->LocalPeerId();
    guest_canvas.SetActiveTool(ToolId::Pen);
    DrawStroke(guest_canvas, QPointF(500, 300));
    assert(WaitUntil([&]() { return settled() && same_doc(); }));
    assert(host_doc->FindLayerById(guest_layer)->Grid().ActiveTileCount() > 0);

    std::cout << "[2] A conexão cai; ela pinta fora do ar e volta sozinha..." << std::endl;
    int reloads = 0;
    QObject::connect(client, &Coop::CoopSession::documentReloaded, [&reloads]() { ++reloads; });
    const uint64_t before_offline = HashCanvas(*host_doc);
    client->DebugDropConnection();
    assert(client->IsReconnecting());
    assert(guest_window.statusBar()->currentMessage().contains("Reconectando"));
    DrawStroke(guest_canvas, QPointF(300, 420));          // a tela não trava: o traço aparece nela
    assert(HashCanvas(*guest_doc) != before_offline);
    assert(client->QueuedActions() == 1);
    assert(WaitUntil([&]() { return settled() && same_doc(); }));
    assert(HashCanvas(*host_doc) != before_offline);      // o traço feito fora do ar chegou
    assert(client->LocalPeerId() == guest_id && reloads == 0);
    assert(host->Peers().size() == 2);                    // para o anfitrião ela nunca saiu
    assert(guest_window.ActiveCanvas() == guest_doc);     // a mesma aba, o mesmo documento

    std::cout << "[3] Cai com um traço em andamento e a volta recarrega o documento inteiro..." << std::endl;
    BeginStroke(guest_canvas, QPointF(520, 200));         // caneta na tela, sem soltar
    assert(!guest_canvas.LiveStrokeOldTiles().empty());
    client->DebugDropConnection();
    assert(WaitUntil([&]() { return host->SuspendedCount() == 1; }));
    host_doc->SetActiveLayerIndex(0);
    host_canvas.SetActiveTool(ToolId::Pen);
    DrawStroke(host_canvas, QPointF(300, 200));           // a sala segue sem ela...
    host->DebugForgetResendHistory(guest_id);             // ...e o que ela perdeu não está mais guardado
    assert(WaitUntil([&]() { return reloads == 1; }));
    assert(guest_canvas.LiveStrokeOldTiles().empty());    // o traço em andamento foi encerrado
    // Ela solta a caneta só agora: não pode travar nem pintar nada a mais.
    Mouse(guest_canvas, QEvent::MouseButtonRelease, QPointF(620, 250), Qt::NoButton);
    assert(WaitUntil([&]() { return settled() && same_doc(); }));
    assert(client->LocalPeerId() == guest_id && host->Peers().size() == 2);
    assert(guest_window.ActiveCanvas() == guest_doc);     // recarregado na mesma aba
    assert(guest_doc->FindLayerById(guest_layer) != nullptr);
    assert(host->OwnerOf(guest_layer) == guest_id);       // as camadas dela continuam dela
    // O traço cortado virou um traço normal no Host (o que ela tinha pintado até a queda).
    assert(host_doc->FindLayerById(guest_layer)->Grid().ActiveTileCount() > 0);

    std::cout << "[4] Depois da recarga a sala segue normal: ela pinta e o anfitrião recebe..." << std::endl;
    const int index = guest_doc->FindLayerIndexById(guest_layer);
    assert(index >= 0);
    guest_doc->SetActiveLayerIndex(static_cast<size_t>(index));
    const uint64_t before_last = HashCanvas(*host_doc);
    DrawStroke(guest_canvas, QPointF(420, 480));
    assert(WaitUntil([&]() { return settled() && same_doc() && HashCanvas(*host_doc) != before_last; }));

    std::cout << "[5] F44d: o anfitrião muda o tamanho do canvas pelo menu, com um Ctrl+T aberto nela..." << std::endl;
    auto* guest_resize = guest_window.findChild<QAction*>("actionTamanhoDoCanvas");
    auto* host_resize = host_window.findChild<QAction*>("actionTamanhoDoCanvas");
    assert(guest_resize && host_resize);
    QStringList boxes;
    auto* responder = new QTimer(&app);
    QObject::connect(responder, &QTimer::timeout, [&boxes]() {
        QWidget* modal = QApplication::activeModalWidget();
        if (auto* box = qobject_cast<QMessageBox*>(modal)) {
            boxes << box->text();
            QAbstractButton* yes = box->button(QMessageBox::Yes);
            (yes ? yes : box->button(QMessageBox::Ok))->click();
        } else if (auto* dialog = qobject_cast<NewCanvasDialog*>(modal)) {
            dialog->findChild<QSpinBox*>("spinWidth")->setValue(1500);
            dialog->findChild<QSpinBox*>("spinHeight")->setValue(1250);
            dialog->accept();
        }
    });
    responder->start(kModalPollMs);
    const int guest_width = guest_doc->Width();
    guest_resize->trigger();   // a convidada não pode
    assert(boxes.size() == 1 && boxes[0].contains("só o anfitrião") && guest_doc->Width() == guest_width);
    guest_window.GetLayerPanelWidget()->SelectionState().SelectSingle(guest_layer);
    guest_canvas.StartTransform();
    assert(guest_canvas.IsTransformActive());
    host_resize->trigger();
    responder->stop();
    assert(boxes.size() == 2 && boxes[1].contains("Todos na sala"));
    assert(host_doc->Width() == 1500 && host_doc->Height() == 1250);
    assert(WaitUntil([&]() { return reloads == 2 && settled() && same_doc(); }));
    assert(!guest_canvas.IsTransformActive() && guest_doc->Width() == 1500);
    const auto shows_size = [](StartMain& window) {
        for (const QLabel* label : window.statusBar()->findChildren<QLabel*>()) {
            if (label->text().contains("1500 × 1250")) {
                return true;
            }
        }
        return false;
    };
    assert(shows_size(host_window) && shows_size(guest_window));
    assert(guest_doc->ActiveLayer()->Id() == guest_layer);   // ela continua na camada dela
    const uint64_t before_resized = HashCanvas(*host_doc);
    DrawStroke(guest_canvas, QPointF(420, 380));
    assert(WaitUntil([&]() { return settled() && same_doc() && HashCanvas(*host_doc) != before_resized; }));

    FindAction(host_window.menuBar(), "&Conexão", "&Encerrar sala")->trigger();
    auto* closer = new QTimer(&app);
    bool box_closed = false;
    QObject::connect(closer, &QTimer::timeout, [&box_closed]() {
        if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            box_closed = true;
            box->reject();
        }
    });
    closer->start(kModalPollMs);
    assert(WaitUntil([&]() { return box_closed; }));
    closer->stop();
    std::cout << "CoopResumeUi: todos os testes passaram." << std::endl;
    return 0;
}
