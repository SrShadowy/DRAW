#include "../src/ui/main_window/startmain.h"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/workspace/workspace_layout_store.hpp"
#include "../src/ui/workspace/workspace_profile_store.hpp"
#include <QApplication>
#include <QByteArray>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenuBar>
#include <QMetaObject>
#include <QScrollArea>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QTemporaryDir>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void SendTab(QWidget& target, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Tab, mods);
    QApplication::sendEvent(&target, &press);
}

QByteArray LayoutFileContent() {
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                         + "/draw_layout.bin";
    QFile f(path);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return f.readAll();
}

void ToggleViaKey(StartMain& window) {
    const bool invoked = QMetaObject::invokeMethod(&window, "ToggleImmersiveMode", Qt::DirectConnection);
    assert(invoked);
}

// Tempo para o debounce da gravacao do layout disparar com folga.
constexpr int kSaveSettleMs = Draw::kLayoutSaveDebounceMs * 3;

void PumpFor(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

bool ProfileShowsLayerDock(const StartMain& window) {
    const Draw::WorkspaceProfile* active = window.ProfileStore().ActiveProfile();
    assert(active);
    return (active->visible_components & Draw::ToMask(Draw::ComponentVisibility::DockLayer)) != 0;
}

} // namespace

static void TestToggleRestoresStateExactly() {
    std::cout << "[Teste 1] TAB esconde a HUD; 2o TAB restaura saveState() identico..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    const QByteArray before = window.saveState();
    assert(!before.isEmpty());
    assert(!window.IsImmersiveMode());

    auto* menu = window.menuBar();
    auto* status = window.statusBar();
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    auto* quick = window.findChild<QScrollArea*>("QuickBarScrollArea");
    auto* dock_layer = window.findChild<QDockWidget*>("DockLayer");
    assert(menu && status && tabs && quick && dock_layer);
    assert(menu->isVisible() && status->isVisible() && tabs->isVisible() && quick->isVisible());

    ToggleViaKey(window);
    assert(window.IsImmersiveMode());
    assert(!menu->isVisible());
    assert(!status->isVisible());
    assert(!tabs->isVisible());
    assert(!quick->isVisible());
    assert(!dock_layer->isVisible());
    assert(window.GetCanvasWidget()->isVisible());

    ToggleViaKey(window);
    assert(!window.IsImmersiveMode());
    assert(window.saveState() == before);
    assert(menu->isVisible() && status->isVisible() && tabs->isVisible() && quick->isVisible());
    assert(dock_layer->isVisible());
}

static void TestHiddenDockStaysHidden() {
    std::cout << "[Teste 2] Painel escondido antes do TAB nao ressuscita no 2o TAB..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* scratch = window.findChild<QDockWidget*>("DockScratchpad");
    assert(scratch);
    scratch->hide();
    QApplication::processEvents();
    const QByteArray before = window.saveState();
    assert(!scratch->isVisible());

    ToggleViaKey(window);
    ToggleViaKey(window);
    assert(!scratch->isVisible());
    assert(window.saveState() == before);
}

static void TestFloatingDockKeepsGeometry() {
    std::cout << "[Teste 3] Dock flutuante (caso da print) volta na mesma posicao..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    auto* dock = window.findChild<QDockWidget*>("DockColor");
    assert(dock);
    dock->setFloating(true);
    dock->move(260, 180);
    dock->resize(320, 340);
    QApplication::processEvents();
    assert(dock->isFloating());
    const QRect before = dock->geometry();
    const QByteArray state_before = window.saveState();

    ToggleViaKey(window);
    ToggleViaKey(window);
    assert(dock->isFloating());
    assert(dock->geometry() == before);
    assert(window.saveState() == state_before);
}

static void TestRealTabKeyAndGuards() {
    std::cout << "[Teste 4] TAB real alterna; Shift+Tab e QLineEdit nao alternam..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    SendTab(*window.GetCanvasWidget());
    assert(window.IsImmersiveMode());
    SendTab(*window.GetCanvasWidget());
    assert(!window.IsImmersiveMode());

    SendTab(*window.GetCanvasWidget(), Qt::ShiftModifier);
    assert(!window.IsImmersiveMode());

    auto* edit = new QLineEdit(&window);
    edit->show();
    edit->setFocus();
    QApplication::processEvents();
    SendTab(*edit);
    assert(!window.IsImmersiveMode());
    edit->hide();
}

static void TestTabDoesNotWriteLayoutFile() {
    std::cout << "[Teste 5] TAB nao grava draw_layout.bin..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();
    const QByteArray before = LayoutFileContent();

    ToggleViaKey(window);
    ToggleViaKey(window);
    QApplication::processEvents();
    assert(LayoutFileContent() == before);
}

static void TestResizeWhileImmersiveKeepsHud() {
    std::cout << "[Teste 6] Redimensionar no modo imersivo: o 2o TAB devolve a HUD..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();
    auto* menu = window.menuBar();
    auto* dock_layer = window.findChild<QDockWidget*>("DockLayer");
    assert(menu && dock_layer && dock_layer->isVisible());

    ToggleViaKey(window);
    window.resize(900, 600);
    PumpFor(kSaveSettleMs);   // a gravacao agendada pelo resize roda com a HUD escondida
    assert(ProfileShowsLayerDock(window));

    ToggleViaKey(window);
    assert(!window.IsImmersiveMode());
    assert(menu->isVisible());
    assert(dock_layer->isVisible());
}

static void TestCloseWhileImmersiveKeepsHud() {
    std::cout << "[Teste 7] Fechar no modo imersivo nao grava a HUD escondida..." << std::endl;
    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();

    ToggleViaKey(window);
    window.close();
    QApplication::processEvents();
    assert(ProfileShowsLayerDock(window));
}

static void TestProfileSavedAllHiddenIsRepaired() {
    std::cout << "[Teste 8] Perfil gravado com tudo escondido (bug antigo do TAB) abre com a HUD..." << std::endl;
    Draw::WorkspaceStoreData data;
    Draw::WorkspaceProfile broken = Draw::WorkspaceProfileIO::MakeDefaultProfile(Draw::LayoutSnapshot{});
    broken.visible_components = Draw::ToMask(Draw::ComponentVisibility::None);
    data.profiles.push_back(broken);
    data.active_index = 0;
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/"
                         + Draw::kWorkspaceStoreFileName;
    assert(Draw::WorkspaceProfileIO::Save(path.toStdString(), data));

    StartMain window;
    window.resize(1200, 800);
    window.show();
    window.activateWindow();
    QApplication::processEvents();
    auto* dock_layer = window.findChild<QDockWidget*>("DockLayer");
    assert(dock_layer);
    assert(window.menuBar()->isVisible());
    assert(dock_layer->isVisible());
    assert(ProfileShowsLayerDock(window));
}

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);

    TestToggleRestoresStateExactly();
    TestHiddenDockStaysHidden();
    TestFloatingDockKeepsGeometry();
    TestRealTabKeyAndGuards();
    TestTabDoesNotWriteLayoutFile();
    TestResizeWhileImmersiveKeepsHud();
    TestCloseWhileImmersiveKeepsHud();
    TestProfileSavedAllHiddenIsRepaired();
    std::cout << "ImmersiveMode: todos os testes passaram." << std::endl;
    return 0;
}
