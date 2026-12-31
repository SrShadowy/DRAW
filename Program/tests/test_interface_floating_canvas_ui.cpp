// F67 — O canvas solto numa janela (Ctrl+Shift+F) com as interfaces por zonas: solta, desenha, volta e
// reabre nas quatro, e a janela principal continua servindo de painel enquanto ele está fora.
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/canvas/canvas_snapshot_view.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/canvas/floating_canvas_host.hpp"
#include "../src/ui/document/doc_tab_bar.hpp"
#include "../src/ui/document/document_controller.hpp"
#include "interface_panels_fixture.hpp"

namespace {

constexpr int kDocumentSide = 256;

void Settle() {
    DrawTest::PumpEventsFor(20);
    QApplication::processEvents();
}

void DrawStroke(CanvasWidget& canvas) {
    const QPoint start = canvas.mapToGlobal(canvas.rect().center());
    Send(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
    Send(canvas, QEvent::MouseMove, start + QPoint(40, 10), Qt::LeftButton);
    Send(canvas, QEvent::MouseButtonRelease, start + QPoint(40, 10), Qt::NoButton);
    Settle();
}

bool LivesInMain(const Panels& p) {
    return p.window.GetCanvasWidget()->window() == &p.window;
}

// Todas as colunas de painel e barras da interface estão na tela.
bool AllZonesShown(const Panels& p) {
    return std::all_of(kAllZones.begin(), kAllZones.end(), [&p](ZoneId id) {
        return !p.Spec().At(id).on || (p.shell->Frame(id).isVisible() && p.shell->rect().contains(p.shell->Frame(id).geometry()));
    });
}

void PressTab(StartMain& window) {
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QApplication::sendEvent(window.GetCanvasWidget(), &press);
    Settle();
}

void TestFloatAndDock(const QString& key) {
    std::cout << "[1] Soltar, desenhar e reencaixar: " << key.toStdString() << std::endl;
    Panels p(key);
    Settle();
    CanvasWidget& canvas = *p.window.GetCanvasWidget();
    const QRect home = canvas.geometry();
    p.window.findChild<QAction*>("actionCanvasFlutuante")->trigger();
    Settle();
    Check(p.window.IsCanvasFloating() && !LivesInMain(p) && canvas.isVisible(), key + ": o canvas sai para a janela dele");
    Check(AllZonesShown(p), key + ": com ele fora, nada fica escondido na principal");
    Shot(p.window, "solto_" + key);
    const size_t steps = canvas.History().UndoSteps();
    DrawStroke(canvas);
    Check(canvas.History().UndoSteps() == steps + 1, key + ": desenha solto");
    p.window.DockCanvas();
    Settle();
    Check(LivesInMain(p) && canvas.geometry() == home, key + ": volta para o mesmo lugar e tamanho");
    PressTab(p.window);
    PressTab(p.window);
    Check(canvas.geometry() == home, key + ": e o Tab continua indo e voltando");
}

void TestTabWhileFloating(const QString& key) {
    std::cout << "[2] Tab com o canvas solto: " << key.toStdString() << std::endl;
    Panels p(key);
    Settle();
    p.window.FloatCanvas();
    Settle();
    PressTab(p.window);
    Check(LivesInMain(p) || AllZonesShown(p), key + ": nunca sobra uma janela vazia");
}

void TestSwitchWhileFloating() {
    std::cout << "[3] Trocar de interface com o canvas solto" << std::endl;
    Panels p("classico");
    p.window.FloatCanvas();
    Settle();
    for (const char* key : {"imersivo", "estudio", "essencial", "classico"}) {
        InstallInterface(p.window, key);
        Settle();
        Check(!LivesInMain(p) && p.window.GetCanvasWidget()->isVisible(), QString("continua solto em ") + key);
        Check(AllZonesShown(p), QString("e tudo à vista em ") + key);
    }
    p.window.DockCanvas();
    Settle();
    Check(LivesInMain(p) && p.window.GetCanvasWidget()->width() == p.shell->CenterRect().width(), "e volta na de agora");
}

void TestTwoDocuments() {
    std::cout << "[4] Um solto e outro encaixado" << std::endl;
    Panels p("imersivo");
    for (const char* name : {"A.draw", "B.draw"}) {
        DocumentController::OpenCanvasAsDocument(p.window, std::make_shared<Canvas>(kDocumentSide, kDocumentSide, 72.0), name, "");
    }
    Settle();
    auto* tabs = p.window.findChild<DocTabBar*>("DocTabBar");
    const int floated = tabs->currentIndex();
    p.window.FloatCanvas();
    Settle();
    Check(!tabs->isTabVisible(floated) && AllZonesShown(p), "a aba dele sai da barra e os painéis ficam");
    tabs->setCurrentIndex(floated == 0 ? 1 : 0);
    Settle();
    Check(LivesInMain(p) && !p.shell->Frame(ZoneId::Right1).isVisible(), "editando o encaixado, a imersiva se esconde de novo");
    p.window.DockAllCanvases();
    Settle();
    Check(tabs->isTabVisible(floated), "reencaixado, a aba volta");
}

void TestNextOpening() {
    std::cout << "[5] Fechar solto e abrir de novo" << std::endl;
    {
        Panels p("classico");
        p.window.FloatCanvas();
        Settle();
        p.window.GetFloatingCanvasHost()->setGeometry(120, 90, 640, 480);
        p.window.close();
    }
    Panels p("classico");
    Settle();
    const auto* host = p.window.GetFloatingCanvasHost();
    Check(p.window.IsCanvasFloating() && host && host->size() == QSize(640, 480), "abre solto, no tamanho em que estava");
    p.window.DockCanvas();
    Settle();
    Check(LivesInMain(p) && p.window.GetCanvasWidget()->width() == p.shell->CenterRect().width(), "e volta para o meio das zonas");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    qunsetenv(kInterfaceEnvVar);
    QApplication app(argc, argv);
    InstallAppAppearance();
    for (const char* key : {"classico", "estudio", "essencial", "imersivo"}) {
        TestFloatAndDock(key);
        TestTabWhileFloating(key);
    }
    TestSwitchWhileFloating();
    TestTwoDocuments();
    TestNextOpening();
    std::cout << (g_failures ? "falhas: " + std::to_string(g_failures) : std::string("todos os testes passaram")) << std::endl;
    return g_failures ? 1 : 0;
}
