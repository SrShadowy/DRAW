// F67 — Os retoques das barras: o + ao lado das abas, o botão de claro e escuro, a frase do
// estabilizador, pressão, simetria e guia, e Ctrl+Alt+Home de volta à Clássico.
#include "../src/ui/canvas/canvas_guide_handler.hpp"
#include "../src/ui/canvas/canvas_symmetry_handler.hpp"
#include "../src/ui/document/doc_tab_bar.hpp"
#include "../src/ui/interface/interface_colors.hpp"
#include "../src/ui/interface/theme_switch.hpp"
#include "../src/ui/theme/live_theme.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "interface_panels_fixture.hpp"
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QTimer>

namespace {

constexpr double kLightTouch = 0.3;
constexpr char kOwnAccent[] = "#AA3377";

QWidget* PieceOf(const Panels& p, const QString& id) {
    for (const ZoneId zone : kAllZones) {
        for (const ZoneFrame::ShownPiece& piece : p.shell->Frame(zone).Pieces()) {
            if (piece.id == id) {
                return piece.widget;
            }
        }
    }
    return nullptr;
}

QToolButton& Button(const Panels& p, const char* id) {
    return *qobject_cast<QToolButton*>(PieceOf(p, QLatin1String(id)));
}

void Use(Panels& p, const QString& key) {
    InstallInterface(p.window, key);
    QApplication::processEvents();
}

// Só confere quem abre a janela: responder a ela é assunto de outro teste.
void TestNewDrawing(Panels& p) {
    for (const char* key : {"classico", "estudio", "essencial", "imersivo"}) {
        Use(p, key);
        const QWidget* tabs = PieceOf(p, "abas");
        const QToolButton& plus = Button(p, "novo");
        const int gap = plus.mapToGlobal(QPoint(0, 0)).x() - tabs->mapToGlobal(QPoint(tabs->width(), 0)).x();
        Check(gap >= 0 && gap < plus.width(), QString("%1: o + encosta nas abas (%2 px)").arg(key).arg(gap));
        Shot(p.window, QString("retoques_%1").arg(key));
    }
    Use(p, "essencial");
    bool opened = false;
    QTimer::singleShot(0, &p.window, [&opened]() {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            opened = true;
            dialog->reject();
        }
    });
    Button(p, "novo").click();
    Check(opened, "o + abre a janela de desenho novo");
}

// As barras de cima abertas por cima do desenho: na Imersivo e na Clássico recolhida com Tab.
void TestOpenEdges(Panels& p) {
    for (const char* key : {"imersivo", "classico", "estudio"}) {
        for (const int width : {1366, 1920}) {
            p.window.resize(width, kWindow.height());
            Use(p, key);
            if (p.Spec().At(ZoneId::Top1).mode != ZoneMode::Edge) {
                p.shell->ToggleImmersive();
            }
            QApplication::processEvents();
            const QPoint top(p.shell->width() / 2, 2);
            p.shell->PointerAt(top, false);
            const ZoneId last = p.Spec().At(ZoneId::Top3).on ? ZoneId::Top3 : ZoneId::Top1;
            DrawTest::WaitFor([&]() { return p.shell->Frame(last).geometry() == p.shell->ZoneRect(last); }, kWaitMs);
            const QString where = QString("%1 em %2 px: ").arg(key).arg(width);
            for (const ZoneId id : {ZoneId::Top1, ZoneId::Top2, ZoneId::Top3}) {
                Check(p.shell->Frame(id).OverflowPieces().isEmpty(), where + "nada vai para o »");
            }
            const QWidget* tabs = PieceOf(p, "abas");
            Check(tabs->width() >= tabs->sizeHint().width(), where + "a aba do desenho aparece inteira");
            Check(key != QString("classico") || p.shell->Frame(last).width() < width / 2, where + "a barra das abas não estica");
            if (const auto* menu = qobject_cast<QMenuBar*>(PieceOf(p, "menu"))) {
                const auto* folded = menu->findChild<QToolButton*>("qt_menubar_ext_button");
                Check(!folded || !folded->isVisible(), where + "os nomes do menu aparecem");
            }
            Shot(p.window, QString("borda_%1_%2").arg(key).arg(width));
        }
    }
    p.window.resize(kWindow);
    Use(p, "essencial");
}

void TestTheme(Panels& p) {
    ThemeSpec mine = ThemePresets::SoftGraphite();
    mine.colors.brand.primary = kOwnAccent;
    ChooseOwnTheme(mine);
    const auto press = [&p]() {
        Button(p, "tema").click();
        QApplication::processEvents();
    };
    press();
    Check(LiveTheme::IsLight(), "do escuro, vai para o claro");
    ThemeSpec saved;
    Check(ThemeStorage::LoadFromFile(ThemeStorage::DefaultFilePath(), saved).ok && SameTheme(saved, Theme::Active()),
          "e fica gravado");
    Shot(p.window, "retoques_essencial_claro");
    press();
    Check(SameTheme(Theme::Active(), mine), "de volta ao escuro, é o tema da pessoa");
    Check(RememberInterfaceColors(true), "liga as cores da interface");
    ApplyColorsOf(QStringLiteral("essencial"));
    press();
    Check(LiveTheme::IsLight() && !UsesInterfaceColors(), "com as cores da interface, o botão passa na frente");
    press();
    Check(SameTheme(Theme::Active(), mine), "e o tema da pessoa continua guardado");
}

void TestStabilizer(Panels& p) {
    ToolPanelWidget& panel = *p.window.GetToolPanelWidget();
    panel.SelectTool(ToolId::Brush);
    const QWidget* piece = PieceOf(p, "suav");
    QStringList phrases;
    for (const int level : {0, 1, 6, 11, 16}) {
        panel.SetStabilizerLevel(level);
        phrases << piece->toolTip();
        const auto* note = p.window.findChild<QLabel*>("stabilizerPhrase");
        Check(note && note->text() == piece->toolTip(), "o painel diz o mesmo que a barra");
    }
    Check(phrases.removeDuplicates() == 0 && !phrases.contains(QString()), "cada faixa tem a frase dela");
    auto* levels = piece->findChild<QComboBox*>();
    levels->showPopup();
    QApplication::processEvents();
    Shot(*levels->view()->window(), "retoques_niveis");
    levels->hidePopup();
}

void TestPressure(Panels& p) {
    const CanvasWidget& canvas = *p.window.GetCanvasWidget();
    const double curved = canvas.PenPressure(kLightTouch);
    Check(curved > 0 && curved < 1, "ligada, a força conta");
    Button(p, "press").click();
    Check(canvas.PenPressure(kLightTouch) == 1 && canvas.PenPressure(0) == 0, "desligada, o traço sai cheio");
    Use(p, "estudio");
    Check(canvas.PenPressure(kLightTouch) == curved, "interface sem o botão religa a pressão");
    Use(p, "essencial");
    Check(Button(p, "press").isChecked(), "e o botão volta aceso");
}

void Choose(QToolButton& button, int row) {
    emit button.menu()->aboutToShow();
    button.menu()->actions().at(row)->trigger();
}

void TestSymmetryAndGuide(Panels& p) {
    CanvasWidget& canvas = *p.window.GetCanvasWidget();
    ToolPanelWidget& panel = *p.window.GetToolPanelWidget();
    panel.SelectTool(ToolId::Brush);
    QToolButton& symmetry = Button(p, "simet");
    symmetry.click();
    Check(CanvasSymmetryHandler::Settings(canvas).mode == SymmetryMode::LeftRight && symmetry.isChecked(), "liga a simetria");
    Choose(symmetry, 3);
    Check(CanvasSymmetryHandler::Settings(canvas).mode == SymmetryMode::Radial && symmetry.isChecked(), "a setinha troca o tipo");
    CanvasSymmetryHandler::Toggle(canvas);
    Check(!symmetry.isChecked(), "o atalho apaga o botão");
    QToolButton& guide = Button(p, "guia");
    Choose(guide, 4);   // depois das quatro réguas: reta, livre, elipse e curva
    Check(CanvasGuideHandler::Guide(canvas).kind == GuideKind::Perspective1 && guide.isChecked(), "liga a perspectiva");
    Check(panel.CurrentToolId() == ToolId::Brush, "a perspectiva já vale: continua no pincel");
    Shot(p.window, "retoques_ajudas");
    guide.click();
    Check(CanvasGuideHandler::Guide(canvas).kind == GuideKind::Off && !guide.isChecked(), "desliga a guia");
    Choose(guide, 0);
    Check(panel.CurrentToolId() == ToolId::Ruler, "régua sem régua no desenho: entrega a ferramenta");
    const QWidget* pressure = PieceOf(p, "press");
    Check(DrawTest::WaitFor([pressure]() { return !pressure->isVisible(); }, kWaitMs), "a pressão não serve à Régua");
    Check(guide.isVisible() && symmetry.isVisible(), "com ela, ficam as duas que ela arruma");
    guide.click();
    panel.SelectTool(ToolId::Brush);
}

void TestWayBack(Panels& p) {
    p.shell->ToggleImmersive();
    p.window.activateWindow();
    DrawTest::WaitFor([&p]() { return p.window.isActiveWindow(); }, kWaitMs);
    QKeyEvent key(QEvent::KeyPress, Qt::Key_Home, Qt::ControlModifier | Qt::AltModifier);
    QApplication::sendEvent(p.window.GetCanvasWidget(), &key);
    QApplication::processEvents();
    Check(p.Spec().factory_key == "classico" && ChosenInterface() == "classico", "Ctrl+Alt+Home volta à Clássico e lembra");
    StartMain docked;
    Check(!ReturnToClassic(docked) && !InstalledShell(docked), "com os painéis encaixados não faz nada");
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
    Panels p("essencial");
    TestNewDrawing(p);
    TestOpenEdges(p);
    TestTheme(p);
    TestStabilizer(p);
    TestPressure(p);
    TestSymmetryAndGuide(p);
    TestWayBack(p);
    std::cout << (g_failures ? "falhas: " + std::to_string(g_failures) : std::string("todos os testes passaram")) << std::endl;
    return g_failures ? 1 : 0;
}
