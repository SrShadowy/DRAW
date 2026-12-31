// F67 — A Clássico por zonas no lugar da janela de sempre: o que se usa todo dia tem de caber igual,
// fechar e voltar igual.
#include "../src/ui/document/doc_tab_bar.hpp"
#include "../src/ui/tool_panels/brush_size_strip.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/quick_bar_widget.hpp"
#include "interface_panels_fixture.hpp"
#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>

namespace {

constexpr QSize kSmallScreen(1366, 768);

void Settle() {
    DrawTest::PumpEventsFor(20);
    QApplication::processEvents();
}

void Resize(StartMain& window) {
    window.resize(kSmallScreen);
    Settle();
}

int CanvasWidth(StartMain& window) {
    return window.GetCanvasWidget()->width();
}

void DrawStroke(CanvasWidget& canvas) {
    const QPoint start = canvas.mapToGlobal(canvas.rect().center());
    Send(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
    Send(canvas, QEvent::MouseMove, start + QPoint(60, 20), Qt::LeftButton);
    Send(canvas, QEvent::MouseButtonRelease, start + QPoint(60, 20), Qt::NoButton);
}

void TestRoom(Panels& p) {
    StartMain docked;
    docked.show();
    Resize(docked);
    const int before = CanvasWidth(docked);
    const int now = CanvasWidth(p.window);
    std::cout << "desenho: " << before << " px na de sempre, " << now << " px na nova" << std::endl;
    Check(now >= before - 10, QString("o desenho não perde lugar (%1 contra %2)").arg(now).arg(before));
}

void TestNothingCut(Panels& p) {
    auto* tabs = p.window.findChild<DocTabBar*>("DocTabBar");
    DrawStroke(*p.window.GetCanvasWidget());   // põe o * na aba e números maiores embaixo
    QApplication::processEvents();
    Check(tabs->tabText(0).startsWith("* "), "o traço marcou o desenho como não salvo");
    Check(tabs->width() >= tabs->sizeHint().width(), "a aba acompanha o * na volta seguinte");
    tabs->setTabText(0, "* Um desenho de nome comprido.draw");
    Settle();
    Check(tabs->width() >= tabs->sizeHint().width(), "nome comprido também cabe");
    auto* status = p.window.findChild<ZoneFrame*>("zoneFrame7")->findChild<QStatusBar*>();
    Check(status != nullptr, "a barra de baixo está na zona dela");
    for (QLabel* label : status ? status->findChildren<QLabel*>() : QList<QLabel*>()) {
        if (label->text().startsWith("RAM")) {
            label->setText("RAM: 12345 KB");
        }
    }
    Settle();
    for (const QLabel* label : status ? status->findChildren<QLabel*>() : QList<QLabel*>()) {
        Check(!label->isVisible() || label->width() >= label->sizeHint().width(), "inteiro: " + label->text());
    }
    Shot(p.window, "classico_novo");
}

void TestSizes(Panels& p) {
    Check(!p.window.findChild<QWidget*>("sizePresets")->isVisible(), "tamanhos prontos uma vez só");
    auto* strip = p.window.findChild<BrushSizeStrip*>();
    const QPoint more = strip->ButtonRect(strip->Count()).center();
    Send(*strip, QEvent::MouseButtonPress, strip->mapToGlobal(more), Qt::LeftButton);
    auto* menu = strip->findChild<QMenu*>();
    Check(menu && menu->actions().size() == 15, "o … tem todos os da grade");
    if (menu) {
        menu->actions().back()->trigger();
        menu->close();
    }
    Check(p.window.GetToolPanelWidget()->CurrentParams().size == 5000, "e escolhe o maior");
}

void OpenFromMenu(StartMain& window, const char* dock) {
    window.findChild<QDockWidget*>(QLatin1String(dock))->toggleViewAction()->trigger();
    Settle();
    Settle();
}

void TestCloseAndReopen(Panels& p) {
    const QStringList before = p.Spec().At(ZoneId::Left2).pieces;
    for (const auto& [id, dock] : {std::pair("basico", "DockBrushBasic"), std::pair("pinceis", "DockTool"),
                                   std::pair("rasc", "DockScratchpad")}) {
        PanelBox* box = p.Box(id);
        Check(box != nullptr, QString("%1 está à vista").arg(id));
        if (!box) {
            continue;
        }
        box->findChild<QToolButton*>("panelClose")->click();
        Settle();
        Check(!p.Spec().Shows(id) && !p.Box(id), QString("o × fecha %1").arg(id));
        OpenFromMenu(p.window, dock);
        Check(p.Spec().At(ZoneId::Left2).pieces == before && p.Box(id), QString("%1 volta para o mesmo lugar").arg(id));
    }
}

void TestLayoutPicker(Panels& p) {
    const InterfaceSpec before = p.Spec();
    auto* quick = p.window.GetQuickBarWidget();
    for (QComboBox* combo : quick->findChildren<QComboBox*>()) {
        std::cout << "lista " << combo->objectName().toStdString() << ' ' << combo->currentText().toStdString() << ' '
                  << combo->count() << std::endl;
        emit combo->activated(combo->currentIndex());
        Settle();
        Settle();
    }
    Check(p.Spec() == before, "mexer no Layout não desmancha a janela");
    Check(p.shell->findChildren<QFrame*>("zonePanel").isEmpty(), "nem abre painel no meio do desenho");
    for (const QDockWidget* dock : p.window.findChildren<QDockWidget*>()) {
        Check(!dock->isVisible(), "nem traz de volta " + dock->objectName());
    }
    Shot(p.window, "classico_layout");
}

// A Sala continua sendo um painel encaixado, ao lado das zonas.
void TestRoomPanel(Panels& p) {
    QDockWidget* room = p.window.RoomDock();
    const InterfaceSpec before = p.Spec();
    room->show();
    room->raise();
    Settle();
    const QRect dock(room->mapTo(&p.window, QPoint(0, 0)), room->size());
    const QRect zones(p.shell->mapTo(&p.window, QPoint(0, 0)), p.shell->size());
    Check(room->isVisible() && !dock.intersects(zones), "a Sala abre sem cobrir as zonas");
    Check(p.window.rect().contains(dock) && p.window.width() == kSmallScreen.width(), "e cabe na janela");
    Check(p.window.GetCanvasWidget()->width() > dock.width(), "o desenho continua sendo a parte maior");
    Shot(p.window, "classico_sala");
    room->hide();
    Settle();
    Check(p.Spec() == before && p.shell->width() == kSmallScreen.width(), "fechada, tudo volta a como era");
}

QStringList VisibleDocks(StartMain& window) {
    QStringList names;
    for (const QDockWidget* dock : window.findChildren<QDockWidget*>()) {
        if (dock->isVisible()) {
            names << dock->objectName();
        }
    }
    names.sort();
    return names;
}

void TestDockedWindowKept(const QStringList& before) {
    StartMain docked;
    docked.show();
    Resize(docked);
    const QStringList now = VisibleDocks(docked);
    Check(now == before, "a janela de sempre reabre com os painéis dela: " + now.join(' ') + " | antes " + before.join(' '));
    Shot(docked, "classico_de_sempre");
}

void TestNextOpening() {
    QString kept;
    {
        Panels p("classico");
        Resize(p.window);
        p.Box("rasc")->findChild<QToolButton*>("panelClose")->click();
        Settle();
        kept = ChosenInterface();
    }
    Panels p(kept);
    Resize(p.window);
    Check(!p.Spec().Shows("rasc"), "fechado continua fechado na próxima abertura");
    OpenFromMenu(p.window, "DockScratchpad");
    Check(p.Spec().At(ZoneId::Left2).pieces.contains("rasc"), "e o menu ainda o devolve para a coluna");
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
    QStringList docks;
    {
        StartMain docked;
        docked.show();
        Resize(docked);
        docks = VisibleDocks(docked);
    }
    {
        Panels p("classico");
        Resize(p.window);
        TestNothingCut(p);
        TestRoom(p);
        TestSizes(p);
        TestCloseAndReopen(p);
        TestLayoutPicker(p);
        TestRoomPanel(p);
    }
    TestDockedWindowKept(docks);
    TestNextOpening();
    std::cout << (g_failures ? "falhas: " + std::to_string(g_failures) : std::string("todos os testes passaram")) << std::endl;
    return g_failures ? 1 : 0;
}
