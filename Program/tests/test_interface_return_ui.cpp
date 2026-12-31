// F67 — Voltar aos painéis encaixados com o DRAW aberto: depois de qualquer interface por zonas a janela
// tem de ser a mesma de antes, ponto por ponto, e continuar funcionando como quem nunca trocou.
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "interface_panels_fixture.hpp"
#include <QCheckBox>
#include <QMenuBar>
#include <QStatusBar>

namespace {

constexpr int kSettleMs = 60;
constexpr int kPreviewMs = 600;   // a prévia do pincel é desenhada um pouco depois
constexpr const char* kKeys[] = {"classico", "estudio", "essencial", "imersivo"};

void Settle() {
    DrawTest::PumpEventsFor(kSettleMs);
    QApplication::processEvents();
}

QDockWidget& Dock(const StartMain& window, const char* name) {
    return *window.findChild<QDockWidget*>(name);
}

// A janela inteira, sem o que muda sozinho: a barra de status mostra memória e horário do salvamento.
QImage Picture(StartMain& window) {
    window.statusBar()->clearMessage();
    QImage image = window.grab().toImage();
    const QRect status(window.statusBar()->mapTo(&window, QPoint(0, 0)), window.statusBar()->size());
    return image.copy(0, 0, image.width(), status.top());
}

QString Difference(const QImage& a, const QImage& b) {
    if (a.size() != b.size()) {
        return QString("tamanho %1x%2 e %3x%4").arg(a.width()).arg(a.height()).arg(b.width()).arg(b.height());
    }
    QRect changed;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            if (a.pixel(x, y) != b.pixel(x, y)) {
                changed |= QRect(x, y, 1, 1);
            }
        }
    }
    return changed.isEmpty() ? QString()
                             : QString("%1x%2 em %3,%4").arg(changed.width()).arg(changed.height()).arg(changed.x()).arg(changed.y());
}

void CheckSame(StartMain& window, const QImage& before, const QString& what) {
    const QImage now = Picture(window);
    const QString difference = Difference(before, now);
    if (!difference.isEmpty()) {
        const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
        const QString name = QString::number(g_failures) + '_' + QString(what).replace(' ', '_');
        if (!folder.isEmpty()) {
            before.save(QDir(folder).filePath("volta_" + name + "_1_antes.png"));
            now.save(QDir(folder).filePath("volta_" + name + "_2_depois.png"));
        }
    }
    Check(difference.isEmpty(), what + (difference.isEmpty() ? QString() : " (difere: " + difference + ")"));
}

void Open(StartMain& window) {
    window.resize(kWindow);
    window.show();
    Settle();
}

void PressTab(StartMain& window) {
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QApplication::sendEvent(window.GetCanvasWidget(), &press);
}

void TestSamePicture() {
    std::cout << "[1] A janela de antes, ponto por ponto, depois de cada interface e de todas" << std::endl;
    StartMain window;
    Open(window);
    const QImage before = Picture(window);
    for (const char* key : kKeys) {
        Check(InstallInterface(window, key) != nullptr, QString("monta ") + key);
        Settle();
        InstallInterface(window, QString());
        Settle();
        Check(!InstalledShell(window) && !window.IsDockLayoutHandedOver(), QString("desmonta ") + key);
        CheckSame(window, before, QString("igual depois de ") + key);
    }
    for (const char* key : kKeys) {
        InstallInterface(window, key);
        Settle();
    }
    InstallInterface(window, QString());
    Settle();
    CheckSame(window, before, "igual depois das quatro seguidas");
    InstallInterface(window, QString());
    CheckSame(window, before, "pedir os painéis já com eles não muda nada");
    window.close();
}

void TestOwnArrangement() {
    std::cout << "[2] O arranjo da pessoa: painel fechado, Recentes solto, largura e aba da Cor" << std::endl;
    StartMain window;
    Open(window);
    Dock(window, "DockScratchpad").hide();
    Dock(window, "DockRecentColors").show();
    Dock(window, "DockHistory").toggleViewAction()->trigger();
    window.resizeDocks({&Dock(window, "DockLayer")}, {380}, Qt::Horizontal);
    window.findChild<QTabWidget*>("colorTabs")->setCurrentIndex(1);
    Settle();
    const QImage before = Picture(window);
    for (const char* key : {"estudio", "classico"}) {
        InstallInterface(window, key);
        Settle();
        InstallInterface(window, QString());
        Settle();
        CheckSame(window, before, QString("igual depois de ") + key);
    }
    Check(Dock(window, "DockRecentColors").widget() == window.findChild<ColorPaletteWidget*>(), "Recentes no painel próprio");
    window.close();
}

void TestOpenedInZones() {
    std::cout << "[3] Aberto já por zonas: a volta usa o arranjo gravado; sem nenhum, o de fábrica" << std::endl;
    QImage before;
    {
        StartMain window;
        Open(window);
        before = Picture(window);
        window.close();
    }
    StartMain window;
    InstallInterface(window, "estudio");
    Open(window);
    InstallInterface(window, QString());
    Settle();
    CheckSame(window, before, "igual à janela que abriu com os painéis");
    window.close();
}

void TestStillWorks() {
    std::cout << "[4] Depois da volta: Tab, camadas, tamanho, avisos e o canvas solto" << std::endl;
    StartMain window;
    Open(window);
    InstallInterface(window, "classico");
    Settle();
    window.FloatCanvas();
    Settle();
    InstallInterface(window, QString());
    Settle();
    Check(window.IsCanvasFloating(), "o canvas solto continua solto");
    window.DockCanvas();
    Settle();
    CanvasWidget& canvas = *window.GetCanvasWidget();
    Check(canvas.window() == &window && canvas.isVisible(), "e volta para a janela dos painéis");
    Check(window.findChild<QTabBar*>("DocTabBar")->height() > 0, "com a barra de abas à vista");

    window.activateWindow();   // sem tela, fechar a janela do canvas não devolve a vez à principal
    Settle();
    // Uma ida e volta antes de comparar: na primeira o Qt arredonda a altura de um painel em 1 px, também
    // na janela que nunca trocou de interface.
    PressTab(window);
    Settle();
    PressTab(window);
    DrawTest::PumpEventsFor(kPreviewMs);
    const QImage before = Picture(window);
    PressTab(window);
    Settle();
    Check(window.IsImmersiveMode() && !Dock(window, "DockLayer").isVisible(), "o Tab é o dos painéis");
    PressTab(window);
    Settle();
    CheckSame(window, before, "e o segundo Tab devolve a janela");

    const size_t boxes = static_cast<size_t>(window.GetLayerPanelWidget()->findChildren<QCheckBox*>().size());
    Check(!window.GetLayerPanelWidget()->IsClean() && boxes >= 3, "as caixas das camadas voltaram");
    window.statusBar()->showMessage("aviso");
    Check(window.statusBar()->isVisible() && window.statusBar()->currentMessage() == "aviso", "os avisos saem na barra à vista");
    Check(window.menuBar()->isVisible() && window.menuBar()->actions().size() > 3, "o menu é o do DRAW");
    Dock(window, "DockLayer").hide();
    Dock(window, "DockLayer").show();
    Settle();
    Check(Dock(window, "DockLayer").isVisible(), "painel fechado e aberto fica aberto");
    window.close();
}

void TestRoomStaysOpen() {
    std::cout << "[6] Voltar durante uma sala: o painel dela continua à vista" << std::endl;
    StartMain window;
    Open(window);
    InstallInterface(window, "classico");
    Settle();
    Dock(window, "DockRoom").show();
    Settle();
    InstallInterface(window, QString());
    Settle();
    Check(Dock(window, "DockRoom").isVisible(), "a Sala aberta não some");
    Check(Dock(window, "DockLayer").isVisible(), "e as Camadas estão com ela");
    Dock(window, "DockRoom").hide();
    window.close();
}

void TestImmersiveReturn() {
    std::cout << "[5] Voltar com a interface recolhida pelo Tab" << std::endl;
    StartMain window;
    Open(window);
    const QImage before = Picture(window);
    InstallInterface(window, "estudio");
    Settle();
    PressTab(window);
    Settle();
    Check(InstalledShell(window)->IsImmersive(), "o Tab recolhe a interface");
    InstallInterface(window, QString());
    Settle();
    Check(!window.IsImmersiveMode(), "não fica no imersivo");
    CheckSame(window, before, "igual à de antes");
    window.close();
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
    TestSamePicture();
    TestOwnArrangement();
    TestOpenedInZones();
    TestStillWorks();
    TestImmersiveReturn();
    TestRoomStaysOpen();
    std::cout << (g_failures ? "falhas: " + std::to_string(g_failures) : std::string("todos os testes passaram")) << std::endl;
    return g_failures ? 1 : 0;
}
