// F67 — A Clássico por zonas no lugar da janela de sempre: o que se usa todo dia tem de caber igual,
// fechar e voltar igual.
#include "../src/ui/document/doc_tab_bar.hpp"
#include "../src/ui/tool_panels/brush_size_strip.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/tool_panels/quick_bar_widget.hpp"
#include "interface_panels_fixture.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>

namespace {

constexpr QSize kSmallScreen(1366, 768);
constexpr int kDialogDelayMs = 30;

void Settle() {
    DrawTest::PumpEventsFor(20);
    QApplication::processEvents();
}

void Resize(StartMain& window, const QSize& size = kSmallScreen) {
    window.resize(size);
    Settle();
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

// Escreve no pedido de nome que vai abrir e confirma.
void AnswerName(const QString& name) {
    QTimer::singleShot(kDialogDelayMs, qApp, [name]() {
        auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        Check(dialog != nullptr, "pergunta o nome do layout");
        if (dialog) {
            dialog->setTextValue(name);
            dialog->accept();
        }
    });
}

void PickInList(QComboBox& list, const QString& name) {
    Check(list.findText(name) >= 0, "a lista Layout tem " + name);
    list.setCurrentIndex(list.findText(name));
    Settle();
    Settle();
}

void CheckNoDocks(StartMain& window, const QString& when) {
    for (const QDockWidget* dock : window.findChildren<QDockWidget*>()) {
        Check(!dock->isVisible(), when + ": não traz de volta " + dock->objectName());
    }
}

// Um layout guardado, nas zonas, é uma interface com nome.
void TestLayoutPicker(Panels& p) {
    auto* quick = p.window.GetQuickBarWidget();
    QComboBox* list = nullptr;
    for (QComboBox* combo : quick->findChildren<QComboBox*>()) {
        list = combo->findText("Imersivo") >= 0 ? combo : list;
    }
    Check(list && list->currentText() == p.Spec().name, "a lista mostra a interface em uso");
    if (!list) {
        return;
    }
    const InterfaceSpec mine = p.Spec();
    AnswerName("Só cor");
    emit quick->saveProfileRequested();
    Settle();
    Check(p.Spec().name == "Só cor" && list->currentText() == "Só cor", "o + guarda com o nome e passa a usar");
    p.Box("camadas")->findChild<QToolButton*>("panelClose")->click();
    Settle();
    PickInList(*list, mine.name);
    Check(p.Spec().SameLayout(mine) && p.Box("camadas"), "escolher o de antes traz o arranjo dele");
    PickInList(*list, "Só cor");
    Check(!p.Spec().Shows("camadas") && ChosenInterface() == PathFor("Só cor"), "e o novo lembra do que se mexeu nele");
    PickInList(*list, "Estúdio");
    Check(p.Spec().factory_key == "estudio", "as de fábrica também estão lá");
    CheckNoDocks(p.window, "trocar de layout");
    Check(UseInterface(p.window, PathFor("Só cor")), "volta à minha");
    p.window.findChild<QAction*>("actionArrumarPaineis")->trigger();
    Settle();
    Check(p.Spec().factory_key == "classico", "Arrumar painéis volta à de fábrica");
    Check(LoadInterface(PathFor("Só cor")).has_value(), "sem apagar a minha");
    QFile::remove(PathFor("Só cor"));
    PickInList(*list, "Só cor");
    Check(p.Spec().factory_key == "classico" && list->findText("Só cor") < 0, "apagada por fora: sai da lista e nada muda");
}

void TestPreferencesNote(Panels& p) {
    QTimer::singleShot(kDialogDelayMs, qApp, [&p]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        Check(dialog && dialog->findChild<QTabWidget*>("tabs")->currentWidget()->objectName() == "zonesTab",
              "a engrenagem abre na aba Interface");
        if (!dialog) {
            return;
        }
        Check(dialog->findChild<QLabel*>("zonesLayoutNote") && dialog->findChild<QCheckBox*>("visMenu")->parentWidget()->isHidden(),
              "Painéis explica por que os perfis não valem aqui");
        dialog->findChild<QTabWidget*>("tabs")->setCurrentWidget(dialog->findChild<QWidget*>("layoutsTab"));
        QApplication::processEvents();
        Shot(*dialog, "classico_preferencias");
        dialog->reject();
    });
    emit p.window.GetQuickBarWidget()->manageProfilesRequested();
    Settle();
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

// Em 1024 os dois lados abertos apertam o desenho: soltar o alfinete dos pincéis devolve a coluna a ele.
void TestUnpinGivesRoom() {
    Panels p("classico");
    Resize(p.window, QSize(1024, 768));
    const int before = p.shell->CenterRect().width();
    p.Box("pinceis")->findChild<QToolButton*>("panelPin")->click();
    Settle();
    Settle();
    const int now = p.shell->CenterRect().width();
    std::cout << "1024 sem o alfinete dos pincéis: " << before << " -> " << now << std::endl;
    Check(now > before + 200, "recolher os pincéis alarga o desenho");
    Shot(p.window, "pequena_classico_solto");
}

// Telas HD e menores: cabe sem alargar a janela, e o que se usa a cada traço continua à vista.
void TestSmallScreens(const QString& key) {
    Panels p(key);
    for (const QSize& size : {QSize(1280, 720), QSize(1280, 650), QSize(1152, 648), QSize(1024, 768), QSize(1024, 600)}) {
        Resize(p.window, size);
        const QString where = QString("%1 em %2x%3").arg(key).arg(size.width()).arg(size.height());
        const QRect center = p.shell->CenterRect();
        QStringList moved;
        Check(p.window.size() == size, where + ": a janela não cresce sozinha");
        for (const ZoneId id : kAllZones) {
            const ZoneFrame& frame = p.shell->Frame(id);
            if (!frame.isVisible()) {
                continue;
            }
            Check(p.shell->rect().contains(frame.geometry()), where + ": dentro da janela, " + ZoneName(id));
            moved << frame.OverflowPieces();
        }
        std::cout << where.toStdString() << ": desenho " << center.width() << 'x' << center.height() << ", no »: "
                  << moved.join(' ').toStdString() << std::endl;
        for (const char* needed : {"menu", "menub", "desf", "atual", "tam", "opa", "vista"}) {
            Check(!moved.contains(needed), where + ": continua à vista, " + needed);
        }
        Shot(p.window, "pequena_" + key + QString("_%1x%2").arg(size.width()).arg(size.height()));
    }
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
        TestPreferencesNote(p);
        TestRoomPanel(p);
    }
    TestDockedWindowKept(docks);
    TestNextOpening();
    TestUnpinGivesRoom();
    for (const char* key : {"classico", "estudio", "essencial", "imersivo"}) {
        TestSmallScreens(key);
    }
    std::cout << (g_failures ? "falhas: " + std::to_string(g_failures) : std::string("todos os testes passaram")) << std::endl;
    return g_failures ? 1 : 0;
}
