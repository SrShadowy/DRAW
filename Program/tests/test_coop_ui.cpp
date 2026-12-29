// F14/C1 — Draw Coop na interface: menu "Conexao", documento da sala aberto como aba e cursores
// dos participantes desenhados SO sobre o documento da sala.

#include "../src/ui/main_window/startmain.h"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/document/document_controller.hpp"

#include <QApplication>
#include <QMenu>
#include <QMenuBar>
#include <QTabBar>
#include <QTemporaryDir>
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace Draw;

namespace {

constexpr uint32_t kAnaColor = 0x1E88E5FFu;   // azul da paleta de participantes
constexpr int kColorTolerance = 6;
constexpr int kMinMarkerPixels = 20;

QMenu* FindMenu(QMenuBar* bar, const QString& title) {
    for (QAction* action : bar->actions()) {
        if (action->menu() && action->text() == title) {
            return action->menu();
        }
    }
    return nullptr;
}

QAction* FindAction(QMenu* menu, const QString& text) {
    for (QAction* action : menu->actions()) {
        if (action->text() == text) {
            return action;
        }
    }
    return nullptr;
}

// Pixels da cor do participante no canvas renderizado (marcador + etiqueta).
int CountMarkerPixels(CanvasWidget& widget) {
    const QImage image = widget.grab().toImage().convertToFormat(QImage::Format_RGB32);
    const QColor target((kAnaColor >> 24) & 0xFF, (kAnaColor >> 16) & 0xFF, (kAnaColor >> 8) & 0xFF);
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (std::abs(c.red() - target.red()) <= kColorTolerance &&
                std::abs(c.green() - target.green()) <= kColorTolerance &&
                std::abs(c.blue() - target.blue()) <= kColorTolerance) {
                ++count;
            }
        }
    }
    return count;
}

} // namespace

static void TestConnectionMenu(StartMain& window) {
    std::cout << "[Teste 1] Menu Conexao antes de Ajuda, com estado inicial correto..." << std::endl;
    QMenuBar* bar = window.menuBar();
    QMenu* coop = FindMenu(bar, "&Conexão");
    assert(coop);

    const QList<QAction*> top = bar->actions();
    const qsizetype coop_index = top.indexOf(coop->menuAction());
    assert(coop_index >= 0 && coop_index + 1 < top.size());
    assert(top[coop_index + 1]->text() == "Aj&uda");

    QAction* host = FindAction(coop, "&Criar sala...");
    QAction* join = FindAction(coop, "&Desenhar junto...");
    QAction* leave = FindAction(coop, "&Sair da sala");
    QAction* addresses = FindAction(coop, "En&dereços da sala...");
    QAction* participants = FindAction(coop, "&Participantes");
    assert(host && join && leave && addresses && participants);
    assert(host->isEnabled() && join->isEnabled());
    assert(!leave->isEnabled() && !addresses->isEnabled() && !participants->isEnabled());
    assert(host->isVisible() && join->isVisible());
    assert(!leave->isVisible() && !addresses->isVisible() && !participants->isVisible());
}

static void TestRoomDocumentOpensAsTab(StartMain& window) {
    std::cout << "[Teste 2] Documento recebido da sala abre como aba ativa..." << std::endl;
    auto room_canvas = std::make_shared<Canvas>(320, 240, 300.0);
    DocumentController::OpenCanvasAsDocument(window, room_canvas, "Sala: Teste");
    QApplication::processEvents();
    assert(window.ActiveCanvas() == room_canvas);
    auto* tabs = window.findChild<QTabBar*>("DocTabBar");
    assert(tabs && tabs->tabText(tabs->currentIndex()).contains("Sala: Teste"));
    assert(!room_canvas->IsModified());
}

static void TestCursorOverlayOnlyOnSessionCanvas(StartMain& window) {
    std::cout << "[Teste 3] Cursor do participante aparece so sobre o documento da sala..." << std::endl;
    CanvasWidget* widget = window.GetCanvasWidget();
    CoopCursorOverlay& cursors = widget->CoopCursors();
    const auto canvas = window.ActiveCanvas();
    assert(canvas);

    assert(CountMarkerPixels(*widget) == 0);

    cursors.Bind(canvas.get());
    cursors.Upsert(1, Vec2(canvas->Width() * 0.5, canvas->Height() * 0.5), kAnaColor, "Ana", true);
    cursors.Upsert(2, Vec2(canvas->Width() * 0.3, canvas->Height() * 0.6), 0x43A047FFu, "Bia", true);
    if (qEnvironmentVariableIsSet("DRAW_COOP_UI_SNAPSHOT")) {
        widget->grab().save(qEnvironmentVariable("DRAW_COOP_UI_SNAPSHOT"));
    }
    cursors.Remove(2);
    const int drawn = CountMarkerPixels(*widget);
    std::cout << "  " << drawn << " px do marcador da Ana" << std::endl;
    assert(drawn >= kMinMarkerPixels);

    // Invisivel: some.
    cursors.Upsert(1, Vec2(10, 10), kAnaColor, "Ana", false);
    assert(CountMarkerPixels(*widget) == 0);

    // Ligado a OUTRO documento: nao aparece sobre este.
    const Canvas other(10, 10, 300.0);
    cursors.Upsert(1, Vec2(10, 10), kAnaColor, "Ana", true);
    cursors.Bind(&other);
    assert(CountMarkerPixels(*widget) == 0);

    // Saiu da sala: limpo.
    cursors.Bind(canvas.get());
    assert(CountMarkerPixels(*widget) >= kMinMarkerPixels);
    cursors.Clear();
    assert(CountMarkerPixels(*widget) == 0);
}

int main(int argc, char* argv[]) {
    QTemporaryDir temp_home;
    assert(temp_home.isValid());
    qputenv("HOME", temp_home.path().toUtf8());
    qputenv("XDG_DATA_HOME", temp_home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", temp_home.path().toUtf8());
    QApplication app(argc, argv);

    StartMain window;
    window.resize(1200, 800);
    window.show();
    QApplication::processEvents();

    TestConnectionMenu(window);
    TestRoomDocumentOpensAsTab(window);
    TestCursorOverlayOnlyOnSessionCanvas(window);
    std::cout << "CoopUi: todos os testes passaram." << std::endl;
    return 0;
}
