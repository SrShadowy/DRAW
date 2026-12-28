// Painel de histórico na janela real: fechado de fábrica, abre pelo menu Painéis em aba com Camadas
// (e se comporta com o TAB, ao reabrir o programa e no "Arrumar painéis"), os passos com nome e camada, passos iguais seguidos numa linha só que abre, clicar num
// passo leva o documento até ele, os desfeitos no fim da lista, um traço novo apaga os desfeitos,
// cada documento com o seu, o aviso de passos antigos que já saíram, e numa sala de verdade entre
// duas janelas: só os passos de cada um, e clicar desfaz na sala.
#include "../src/net/coop_client.hpp"
#include "../src/net/coop_host.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/coop/coop_rooms_dialog.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "../src/ui/document/history_panel_widget.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/workspace/workspace_layout_store.hpp"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTabBar>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <cassert>
#include <functional>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kWaitMs = 10000;
constexpr int kModalPollMs = 20;
constexpr int kSaveSettleMs = Draw::kLayoutSaveDebounceMs * 3;
constexpr int kStrokeMoves = 6;
constexpr char kPassword[] = "tinta";

bool WaitUntil(const std::function<bool()>& condition) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > kWaitMs) {
            return false;
        }
        DrawTest::PumpEventsFor(5);
    }
    return true;
}

void ShowWindow(StartMain& window) {
    window.resize(1280, 860);
    window.show();
    QApplication::processEvents();
}

// Abre como o usuário: Visualização → Painéis → Histórico.
HistoryPanelWidget& OpenPanel(StartMain& window) {
    auto* dock = window.findChild<QDockWidget*>("DockHistory");
    if (dock->isHidden()) {
        dock->toggleViewAction()->trigger();
    }
    QApplication::processEvents();
    return *window.GetHistoryPanelWidget();
}

void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

void DrawStroke(StartMain& window, int index) {
    CanvasWidget& canvas = *window.GetCanvasWidget();
    const QPointF start(canvas.width() * 0.35, canvas.height() * 0.3 + index * 14);
    Mouse(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
    for (int i = 1; i <= kStrokeMoves; ++i) {
        Mouse(canvas, QEvent::MouseMove, start + QPointF(14.0 * i, 3.0 * i), Qt::LeftButton);
    }
    Mouse(canvas, QEvent::MouseButtonRelease, start + QPointF(14.0 * kStrokeMoves, 3.0 * kStrokeMoves), Qt::NoButton);
    QApplication::processEvents();
}

uint64_t Hash(const StartMain& window) {
    return TestHash::HashCanvasPixels(*window.ActiveCanvas());
}

// Clique de mouse de verdade na linha.
void ClickRow(HistoryPanelWidget& panel, QTreeWidgetItem* item) {
    assert(item);
    QTreeWidget* list = panel.List();
    list->scrollToItem(item);
    const QPointF at = list->visualItemRect(item).center();
    Mouse(*list->viewport(), QEvent::MouseButtonPress, at, Qt::LeftButton);
    Mouse(*list->viewport(), QEvent::MouseButtonRelease, at, Qt::NoButton);
    QApplication::processEvents();
}

QAction* MenuAction(StartMain& window, const QString& menu_title, const QString& text) {
    for (QAction* top : window.menuBar()->actions()) {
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

// Teste 1 — fechado de fábrica; abre pelo menu na frente de Camadas; TAB, reabrir e voltar à fábrica.
void TestDock() {
    std::cout << "[1] menu Painéis, aba com Camadas, TAB, reabrir e arranjo de fábrica..." << std::endl;
    {
        StartMain window;
        ShowWindow(window);
        auto* history = window.findChild<QDockWidget*>("DockHistory");
        auto* layers = window.findChild<QDockWidget*>("DockLayer");
        assert(history && layers && history->isHidden() && !layers->visibleRegion().isEmpty());
        assert(window.findChild<QMenu*>("menuPaineis")->actions().contains(history->toggleViewAction()));

        OpenPanel(window);
        assert(window.tabifiedDockWidgets(layers).contains(history));
        assert(window.dockWidgetArea(history) == Qt::RightDockWidgetArea);
        assert(!history->visibleRegion().isEmpty() && layers->visibleRegion().isEmpty());   // na frente
        for (int i = 0; i < 2; ++i) {   // TAB esconde e devolve os dois
            const bool toggled = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
            assert(toggled);
            QApplication::processEvents();
        }
        assert(!layers->isHidden() && !history->isHidden());
        assert(window.tabifiedDockWidgets(layers).contains(history));
        DrawTest::PumpEventsFor(kSaveSettleMs);
        window.close();
    }
    StartMain again;   // fechou com Histórico na frente: Camadas não pode sumir
    ShowWindow(again);
    assert(!again.findChild<QDockWidget*>("DockLayer")->isHidden());
    assert(!again.findChild<QDockWidget*>("DockHistory")->isHidden());
    again.findChild<QAction*>("actionArrumarPaineis")->trigger();
    QApplication::processEvents();
    assert(again.findChild<QDockWidget*>("DockHistory")->isHidden());
    assert(!again.findChild<QDockWidget*>("DockLayer")->visibleRegion().isEmpty());
}

// Teste 2 — passos, grupos e ir até um passo.
void TestSteps() {
    std::cout << "[2] passos, grupo de iguais, clicar num passo, refazer e apagar desfeitos..." << std::endl;
    StartMain window;
    ShowWindow(window);
    HistoryPanelWidget& panel = OpenPanel(window);
    QTreeWidget* list = panel.List();
    window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    const size_t base = panel.ShownSteps().done.size();
    assert(base == 0 && list->topLevelItemCount() == 1);

    std::vector<uint64_t> after{Hash(window)};   // documento depois de 0, 1, 2... passos
    for (int i = 0; i < 4; ++i) {
        DrawStroke(window, i);
        after.push_back(Hash(window));
    }
    window.GetToolPanelWidget()->SelectTool(ToolId::Eraser);
    DrawStroke(window, 1);
    after.push_back(Hash(window));
    assert(panel.ShownSteps().done.size() == 5 && panel.ShownSteps().undone.empty());

    // Início, "Caneta × 4" (fechado) e "Borracha", que é onde o documento está.
    assert(list->topLevelItemCount() == 3);
    const QString layer_name = QString::fromStdString(window.ActiveCanvas()->ActiveLayer()->Name());
    assert(list->topLevelItem(1)->text(0) == QString("Caneta — %1  × 4").arg(layer_name));
    assert(list->topLevelItem(1)->childCount() == 4 && !list->topLevelItem(1)->isExpanded());
    assert(list->topLevelItem(2)->text(0) == QString("Borracha — %1").arg(layer_name));
    assert(list->currentItem() == list->topLevelItem(2));

    // Um passo no meio do grupo: volta três de uma vez, num aviso só para o resto do programa.
    list->topLevelItem(1)->setExpanded(true);
    int notices = 0;
    QObject::connect(window.GetCanvasWidget(), &CanvasWidget::historyChanged, &panel, [&notices]() { ++notices; });
    ClickRow(panel, list->topLevelItem(1)->child(1));
    assert(Hash(window) == after[2] && notices == 1);
    assert(panel.ShownSteps().done.size() == 2 && panel.ShownSteps().undone.size() == 3);
    // Os desfeitos ficam no fim, em itálico, na ordem de refazer.
    QTreeWidgetItem* undone_group = list->topLevelItem(2);
    assert(undone_group->childCount() == 2 && undone_group->font(0).italic());
    assert(list->topLevelItem(3)->text(0).startsWith("Borracha"));
    assert(list->topLevelItem(1)->isExpanded());   // o grupo continua aberto
    if (qEnvironmentVariableIsSet("DRAW_HISTORY_UI_SNAPSHOT")) {   // conferência visual, à mão
        window.grab().save(qEnvironmentVariable("DRAW_HISTORY_UI_SNAPSHOT"));
    }

    ClickRow(panel, list->topLevelItem(3));   // o último desfeito: refaz tudo
    assert(Hash(window) == after[5] && panel.ShownSteps().undone.empty());
    ClickRow(panel, list->topLevelItem(0));   // o começo
    assert(Hash(window) == after[0] && panel.ShownSteps().done.empty());

    // Os botões e o desfazer de sempre andam junto com a lista.
    const auto buttons = panel.findChildren<QPushButton*>();
    assert(buttons.size() == 2 && !buttons[0]->isEnabled() && buttons[1]->isEnabled());
    buttons[1]->click();
    QApplication::processEvents();
    assert(Hash(window) == after[1] && panel.ShownSteps().done.size() == 1);

    DrawStroke(window, 5);   // traço novo: o que estava desfeito não existe mais
    assert(panel.ShownSteps().done.size() == 2 && panel.ShownSteps().undone.empty());

    // Camadas também são passos, e clicar volta a camada criada.
    const size_t layers_before = window.ActiveCanvas()->LayerCount();
    window.GetLayerPanelWidget()->OnNewLayerClicked();
    QApplication::processEvents();
    assert(panel.ShownSteps().done.back().name == "Nova Camada");
    ClickRow(panel, list->topLevelItem(0));
    assert(window.ActiveCanvas()->LayerCount() == layers_before && Hash(window) == after[0]);

    // Limite de passos: o que saiu do histórico não volta, e o painel diz.
    window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    window.GetCanvasWidget()->History().SetMaxSteps(3);
    for (int i = 0; i < 5; ++i) {
        DrawStroke(window, i);
    }
    assert(panel.ShownSteps().done.size() == 3 && panel.ShownSteps().old_steps_dropped);
    assert(list->topLevelItem(0)->text(0).contains("já saíram"));

    // Sem a aba à vista não há trabalho; ao voltar, a lista está em dia.
    window.findChild<QDockWidget*>("DockHistory")->hide();
    window.GetCanvasWidget()->Undo();
    QApplication::processEvents();
    assert(panel.ShownSteps().undone.empty());
    OpenPanel(window);
    assert(panel.ShownSteps().undone.size() == 1);
}

void AnswerCoopDialogs(uint16_t port, const QString& nick) {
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

// Teste 3 — sala de verdade entre duas janelas.
void TestRoom() {
    std::cout << "[3] sala entre duas janelas: só os meus passos, e clicar desfaz na sala..." << std::endl;
    QTcpServer port_probe;
    const bool probed = port_probe.listen(QHostAddress::Any, 0);
    assert(probed);
    const uint16_t port = port_probe.serverPort();
    port_probe.close();

    StartMain host_window;
    ShowWindow(host_window);
    StartMain guest_window;
    ShowWindow(guest_window);
    AnswerCoopDialogs(port, "Anfitriao");
    QAction* create = MenuAction(host_window, "&Conexão", "&Criar sala...");
    create->trigger();
    assert(WaitUntil([&]() { return !create->isEnabled(); }));
    AnswerCoopDialogs(port, "Bia");
    MenuAction(guest_window, "&Conexão", "&Entrar em sala...")->trigger();
    const auto host_doc = host_window.ActiveCanvas();
    assert(WaitUntil([&]() {
        const auto& hooks = guest_window.GetLayerPanelWidget()->CoopHooks();
        return hooks.in_session && hooks.in_session();
    }));
    const size_t layers_before = host_doc->LayerCount();
    guest_window.GetLayerPanelWidget()->OnNewLayerClicked();
    assert(WaitUntil([&]() { return host_doc->LayerCount() == layers_before + 1; }));
    assert(WaitUntil([&]() { return guest_window.ActiveCanvas()->LayerCount() == layers_before + 1; }));
    HistoryPanelWidget& mine = OpenPanel(guest_window);
    HistoryPanelWidget& theirs = OpenPanel(host_window);
    const auto same = [&]() { return Hash(host_window) == Hash(guest_window); };
    guest_window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
    assert(WaitUntil([&]() { return same() && mine.ShownSteps().in_room && mine.ShownSteps().done.empty(); }));
    const uint64_t blank = Hash(guest_window);

    std::vector<uint64_t> after{blank};
    for (size_t i = 0; i < 4; ++i) {
        DrawStroke(guest_window, static_cast<int>(i));
        assert(WaitUntil([&]() { return same() && mine.ShownSteps().done.size() == i + 1; }));
        after.push_back(Hash(guest_window));
    }
    assert(theirs.ShownSteps().in_room && theirs.ShownSteps().done.empty());   // não são passos do anfitrião
    assert(mine.List()->topLevelItem(1)->text(0).startsWith("Caneta") &&
           mine.List()->topLevelItem(1)->text(0).endsWith("× 4"));

    mine.List()->topLevelItem(1)->setExpanded(true);
    ClickRow(mine, mine.List()->topLevelItem(1)->child(0));   // volta três
    assert(WaitUntil([&]() { return same() && Hash(host_window) == after[1]; }));
    assert(WaitUntil([&]() { return mine.ShownSteps().done.size() == 1 && mine.ShownSteps().undone.size() == 3; }));
    ClickRow(mine, mine.List()->topLevelItem(2));   // o grupo desfeito: refaz os três
    assert(WaitUntil([&]() { return same() && Hash(host_window) == after[4]; }));
    assert(WaitUntil([&]() { return mine.ShownSteps().done.size() == 4 && mine.ShownSteps().undone.empty(); }));
    assert(mine.ShownSteps().done.back().name == "Caneta");

    // Cada documento com o seu: outra aba da convidada não é da sala e não tem passo nenhum.
    auto* tabs = guest_window.findChild<QTabBar*>("DocTabBar");
    const int room_tab = tabs->currentIndex();
    DocumentController::OpenCanvasAsDocument(guest_window, std::make_shared<Canvas>(300, 200, 300.0), "Outro");
    QApplication::processEvents();
    assert(tabs->count() == 2 && tabs->currentIndex() != room_tab);
    assert(!mine.ShownSteps().in_room && mine.ShownSteps().done.empty());
    tabs->setCurrentIndex(room_tab);
    QApplication::processEvents();
    assert(mine.ShownSteps().in_room && mine.ShownSteps().done.size() == 4);
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    qputenv("LOCALAPPDATA", temp_home.path().toUtf8());
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);

    TestDock();
    TestSteps();
    TestRoom();
    std::cout << "HistoryPanelUi: OK" << std::endl;
    return 0;
}
