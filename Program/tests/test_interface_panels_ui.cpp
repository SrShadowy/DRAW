// Painéis móveis nas interfaces por zonas, na janela real e com o mouse: arrastar pelo nome para outra
// coluna, juntar em abas e separar, soltar por cima do desenho e em janela própria, várias peças numa
// janelinha, voltar para o lugar, puxar larguras e alturas, Navegador e Recentes saindo da Cor, Esc.
// E o arranjo: a de fábrica vira uma cópia, a cópia é a que abre depois, igual.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_palette_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/float_frame.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/interface/panel_box.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr QSize kWindow(1500, 950);
constexpr int kWaitMs = 3000;
constexpr int kDragSteps = 6;
constexpr int kSlideMs = 260;   // passa do deslize das zonas
int g_failures = 0;

void Check(bool ok, const QString& what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

void Shot(QWidget& widget, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        widget.grab().save(QDir(folder).filePath(QStringLiteral("paineis_%1.png").arg(name)));
    }
}

void Send(QWidget& target, QEvent::Type type, const QPoint& global, Qt::MouseButtons held) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, target.mapFromGlobal(global), global, button, held, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

// Pega `grip` no ponto e leva até `to`, como a mão: vários movimentos, com o laço rodando.
void Drag(QWidget& grip, const QPoint& from, const QPoint& to, const std::function<void()>& before_drop = {}) {
    Send(grip, QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= kDragSteps; ++i) {
        Send(grip, QEvent::MouseMove, from + (to - from) * i / kDragSteps, Qt::LeftButton);
        QApplication::processEvents();
    }
    if (before_drop) {
        before_drop();
    }
    Send(grip, QEvent::MouseButtonRelease, to, Qt::NoButton);
    QApplication::processEvents();
    QApplication::processEvents();
}

// A primeira beirada à vista: as da montagem anterior ainda podem estar esperando para ser apagadas.
QWidget* FirstStrip(const ZoneFrame& column) {
    for (QWidget* strip : column.findChildren<QWidget*>("dragStrip")) {
        if (strip->isVisible()) {
            return strip;
        }
    }
    return nullptr;
}

struct Panels {
    StartMain window;
    LiveShell* shell = nullptr;

    explicit Panels(const QString& request) {
        window.resize(kWindow);
        shell = InstallInterface(window, request);
        window.show();
        QApplication::processEvents();
    }
    // O nome (ou o botão) por onde se pega o painel.
    [[nodiscard]] QWidget* Grip(const QString& id) const {
        for (QToolButton* name : shell->findChildren<QToolButton*>("panelName_" + id)) {
            if (name->isVisible()) {
                return name;
            }
        }
        for (const ZoneId zone : kAllZones) {
            for (const ZoneFrame::ShownPiece& piece : shell->Frame(zone).Pieces()) {
                if (piece.id == id && piece.as_button && piece.widget->isVisible()) {
                    return piece.widget;
                }
            }
        }
        return nullptr;
    }
    [[nodiscard]] PanelBox* Box(const QString& id) const {
        for (PanelBox* box : shell->findChildren<PanelBox*>()) {
            if (box->isVisible() && box->Panels().contains(id)) {
                return box;
            }
        }
        return nullptr;
    }
    void Move(const QString& id, const QPoint& to_in_shell, const std::function<void()>& before_drop = {}) {
        QWidget* grip = Grip(id);
        Check(grip != nullptr, "dá para pegar " + id);
        if (grip) {
            Drag(*grip, grip->mapToGlobal(grip->rect().center()), shell->mapToGlobal(to_in_shell), before_drop);
        }
    }
    [[nodiscard]] QRect RectOf(const QString& id) const {
        const PanelBox* box = Box(id);
        return box ? QRect(box->mapTo(shell, QPoint(0, 0)), box->size()) : QRect();
    }
    [[nodiscard]] const InterfaceSpec& Spec() const { return shell->Spec(); }
};

void TestBetweenColumns(Panels& p) {
    std::cout << "[1] Arrastar: outra coluna, coluna vazia, a ordem, e Esc" << std::endl;
    const QRect color = p.RectOf("cor");
    p.Move("basico", color.topLeft() + QPoint(80, 6), [&]() { Shot(p.window, "1_arrastando"); });
    Check(p.Spec().At(ZoneId::Right1).pieces == QStringList({"basico", "cor", "camadas"}), "Básico foi para cima da Cor");
    Check(!p.Spec().At(ZoneId::Left2).pieces.contains("basico"), "e saiu da coluna de antes");
    Check(p.Box("basico") && p.window.GetLayerPanelWidget()->isVisible(), "e os dois estão à vista");
    const InterfaceSpec before = p.Spec();
    QWidget* grip = p.Grip("mais");
    const QPoint from = grip->mapToGlobal(grip->rect().center());
    Send(*grip, QEvent::MouseButtonPress, from, Qt::LeftButton);
    Send(*grip, QEvent::MouseMove, from + QPoint(300, 0), Qt::LeftButton);
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&p.window, &escape);
    Send(*grip, QEvent::MouseButtonRelease, from + QPoint(300, 0), Qt::NoButton);
    QApplication::processEvents();
    Check(p.Spec() == before, "Esc desiste");
    // A coluna vazia do lado direito aparece durante o arrasto.
    const int wide = p.shell->CenterRect().width();
    p.Move("rasc", QPoint(p.shell->CenterRect().right() - 40, p.shell->CenterRect().center().y()));
    Check(p.Spec().At(ZoneId::Right2).on && p.Spec().At(ZoneId::Right2).pieces == QStringList("rasc"), "abre uma coluna nova");
    Check(p.Box("rasc") != nullptr, "larga o bastante para mostrar o painel");
    p.Move("rasc", p.RectOf("mais").bottomLeft() + QPoint(80, -4));
    Check(!p.Spec().At(ZoneId::Right2).on, "coluna que ficou vazia some");
    Check(p.shell->CenterRect().width() == wide, "e devolve o espaço ao desenho");
    Check(p.Spec().At(ZoneId::Left2).pieces.last() == "rasc", "o Rascunho voltou para o fim da coluna");
}

void TestTabs(Panels& p) {
    std::cout << "[2] Abas: soltar no meio junta; clicar troca; puxar a aba separa" << std::endl;
    p.Move("basico", p.RectOf("pinceis").center(), [&]() { Shot(p.window, "2_juntando"); });
    PanelBox* box = p.Box("basico");
    Check(box && box->Panels() == QStringList({"pinceis", "basico"}), "Pincéis e Básico na mesma caixa");
    p.Move("mais", p.RectOf("pinceis").center());
    box = p.Box("mais");
    Check(box && box->Panels().size() == 3, "e cabe mais um");
    if (!box) {
        return;
    }
    auto* name = qobject_cast<QToolButton*>(p.Grip("mais"));
    name->click();
    QApplication::processEvents();
    Check(p.Box("mais")->Current() == "mais", "clicar na aba mostra o painel dela");
    Shot(p.window, "3_abas");
    p.shell->SetSpec(p.Spec());
    QApplication::processEvents();
    Check(p.Box("mais")->Current() == "mais", "a aba aberta continua aberta quando a tela é refeita");
    // Sai a primeira da caixa: as outras duas continuam juntas.
    p.Move("pinceis", p.RectOf("rasc").topLeft() + QPoint(80, 4));
    Check(p.Box("pinceis") != p.Box("basico") && p.Box("basico") == p.Box("mais"), "puxar uma aba tira só ela");
    Check(p.Box("pinceis")->Panels().size() == 1, "e ela fica sozinha");
}

void TestLoose(Panels& p) {
    std::cout << "[3] Janelinhas: soltar no desenho, pôr vários dentro, mover a janelinha e devolver" << std::endl;
    const QPoint middle = p.shell->CenterRect().center();
    p.Move("camadas", middle, [&]() { Shot(p.window, "4_soltando"); });
    Check(p.Spec().floating.size() == 1 && p.shell->Floats().size() == 1, "Camadas ficou solta");
    Check(p.window.GetLayerPanelWidget()->isVisible(), "e à vista");
    if (p.shell->Floats().empty()) {
        return;
    }
    p.Move("rasc", p.RectOf("camadas").bottomLeft() + QPoint(60, -5));
    p.Move("mais", p.RectOf("rasc").center());
    Check(p.Spec().floating.size() == 1 && p.Spec().floating[0].pieces == QStringList({"camadas", "rasc", "mais"}),
          "a mesma janelinha guarda três painéis");
    Check(p.Box("mais") == p.Box("rasc"), "dois deles em aba");
    Shot(p.window, "5_janelinha");
    FloatFrame* frame = p.shell->Floats().front();
    const QPoint corner = frame->pos();
    auto* bar = frame->findChild<QWidget*>("floatBar");
    const QPoint grab = bar->mapToGlobal(QPoint(30, 8));
    Drag(*bar, grab, grab + QPoint(-90, 25));
    frame = p.shell->Floats().front();
    Check(frame->pos() == corner + QPoint(-90, 25), "a barra move a janelinha toda");
    Check(p.Spec().floating[0].pieces.size() == 3 && p.Box("mais") == p.Box("rasc"), "sem desfazer o que há dentro");
    Check(frame->Ids().size() == 3, "e continua com os três");

    QKeyEvent tab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QApplication::sendEvent(p.window.GetCanvasWidget(), &tab);
    Check(!frame->isVisible(), "o Tab esconde as janelinhas junto com o resto");
    QKeyEvent again(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QApplication::sendEvent(p.window.GetCanvasWidget(), &again);
    Check(frame->isVisible(), "e devolve");

    frame->findChild<QToolButton*>("floatOwnWindow")->click();
    QApplication::processEvents();
    frame = p.shell->Floats().front();
    Check(frame->OwnWindow() && frame->isWindow() && frame->isVisible(), "vira uma janela separada");
    Check(p.window.GetLayerPanelWidget()->window() == frame, "com o painel de verdade dentro");
    p.shell->ResizeColumn(ZoneId::Right1, 350);
    p.Move("cor", p.RectOf("basico").topLeft() + QPoint(80, 4));
    Check(p.shell->Floats().front() == frame, "mudar o resto não refaz a janela separada");
    p.shell->ReturnPanels(frame->Ids());
    QApplication::processEvents();
    Check(p.shell->Floats().empty() && p.Spec().floating.empty(), "fechar esvazia a janelinha");
    Check(p.Spec().IndexOfZoneWith("camadas") == static_cast<int>(ZoneId::Right1), "Camadas voltou para a coluna dela");
    Check(p.Spec().IndexOfZoneWith("rasc") == static_cast<int>(ZoneId::Left2), "e o Rascunho para a dele");
}

void TestColorTabs(Panels& p) {
    std::cout << "[4] Navegador e Recentes saem da Cor puxando a aba, e voltam a ser aba" << std::endl;
    auto* tabs = p.window.findChild<QTabWidget*>("colorTabs");
    auto* recent = p.window.findChild<ColorPaletteWidget*>();
    const auto pull = [&](QWidget* page, const QPoint& to) {
        QTabBar* bar = tabs->tabBar();
        const QPoint from = bar->mapToGlobal(bar->tabRect(tabs->indexOf(page)).center() - QPoint(12, 0));
        Drag(*bar, from, p.shell->mapToGlobal(to));
    };
    const QPoint middle = p.shell->CenterRect().center();
    pull(p.window.findChild<QWidget*>("navigator"), middle);
    Check(p.Spec().IndexOfFloatingWith("naveg") == 0 && tabs->count() == 2, "o Navegador saiu da Cor");
    pull(recent, p.RectOf("naveg").center());
    Check(p.Spec().tabbed.contains("recentes") && tabs->count() == 1, "as Recentes foram para a mesma janelinha, em aba");
    Check(!tabs->tabBar()->isVisible() && tabs->isVisible(),
          "a Roda, sozinha, fica sem a aba");
    qobject_cast<QToolButton*>(p.Grip("recentes"))->click();
    Check(recent->isVisible(), "e aparecem ao clicar");
    Shot(p.window, "6_navegador_recentes");
    p.window.findChild<QDockWidget*>("DockRecentColors")->toggleViewAction()->trigger();
    DrawTest::PumpEventsFor(50);
    Check(p.Box("recentes") && p.shell->isAncestorOf(recent), "o menu Painéis não as rouba da janelinha");
    p.shell->ReturnPanels({"naveg", "recentes"});
    QApplication::processEvents();
    Check(tabs->count() == 3 && p.Spec().floating.empty(), "devolvidas, voltam a ser abas da Cor");
    Check(tabs->tabBar()->isVisible(), "e a barra de abas volta");
    auto* detach = tabs->findChild<QToolButton*>("RecentColorsDetachButton");
    Check(detach != nullptr, "com o botão de destacar");
    if (detach) {
        detach->click();
        Check(DrawTest::WaitFor([&]() { return p.Spec().IndexOfFloatingWith("recentes") >= 0; }, kWaitMs),
              "que agora solta as Recentes por cima do desenho");
        p.shell->ReturnPanels({"recentes"});
    }
}

void TestSizes(Panels& p) {
    std::cout << "[5] Puxar a beirada: largura da coluna e altura entre painéis" << std::endl;
    const ZoneFrame& column = p.shell->Frame(ZoneId::Right1);
    auto* strip = column.findChild<QWidget*>("columnWidthStrip");
    const int width = column.width();
    const QPoint edge = strip->mapToGlobal(strip->rect().center());
    Drag(*strip, edge, edge - QPoint(60, 0));
    Check(column.width() == width + 60, "puxar para o desenho alarga a coluna");
    Check(p.shell->ZoneRect(ZoneId::Right1).width() == column.width(), "e o desenho cede o espaço");
    QWidget* between = FirstStrip(p.shell->Frame(ZoneId::Left2));
    Check(between != nullptr, "há uma beirada entre os painéis");
    if (!between) {
        return;
    }
    const QStringList left = p.Spec().At(ZoneId::Left2).pieces;
    const int upper = p.Box(left[0])->height();
    const QPoint line = between->mapToGlobal(between->rect().center());
    Drag(*between, line, line + QPoint(0, 40));
    Check(std::abs(p.Box(left[0])->height() - (upper + 40)) <= 2,
          QString("a de cima cresce o que se puxou (%1 e %2)").arg(upper).arg(p.Box(left[0])->height()));
    Check(p.Spec().panel_heights.value(left[0]) == p.Box(left[0])->height(), "e fica guardado");
    p.shell->SetSpec(p.Spec());
    QApplication::processEvents();
    Check(std::abs(p.Box(left[0])->height() - (upper + 40)) <= 2, "refeita, a coluna mantém as alturas");
    QWidget* rebuilt = FirstStrip(p.shell->Frame(ZoneId::Left2));
    const QPoint back = rebuilt->mapToGlobal(rebuilt->rect().center());
    Drag(*rebuilt, back, back - QPoint(0, 40));
    Check(std::abs(p.Box(left[0])->height() - upper) <= 2 && p.Spec().firm_heights.isEmpty(), "puxar de volta desfaz");
    // Puxar além do que os outros cedem: o painel cresce assim mesmo, e a coluna rola.
    constexpr int kFarPx = 2000;
    QWidget* far = FirstStrip(p.shell->Frame(ZoneId::Left2));
    const QPoint far_from = far->mapToGlobal(far->rect().center());
    Drag(*far, far_from, far_from + QPoint(0, kFarPx));
    Check(std::abs(p.Box(left[0])->height() - (upper + kFarPx)) <= 2, "cresce mais do que a coluna");
    Check(p.Spec().firm_heights.contains(left[0]), "e essa altura fica guardada");
    p.shell->SetSpec(p.Spec());
    QApplication::processEvents();
    Check(std::abs(p.Box(left[0])->height() - (upper + kFarPx)) <= 2, "também ao refazer");
    // Estreita demais para painéis: viram botões, e o botão também se arrasta.
    const QPoint again = strip->mapToGlobal(strip->rect().center());
    Drag(*strip, again, again + QPoint(column.width() - 80, 0));
    Check(p.Spec().At(ZoneId::Right1).size < kNarrowColumnPx && column.Pieces().front().as_button, "estreita, vira botões");
    p.Move("camadas", p.shell->CenterRect().center());
    Check(p.Spec().IndexOfFloatingWith("camadas") >= 0, "puxar o botão solta o painel");
    Check(p.window.GetLayerPanelWidget()->isVisible(), "aberto");
}

void TestHiddenZones() {
    std::cout << "[6] Estúdio: a gaveta aparece para receber, e mostra onde caiu" << std::endl;
    Panels p("estudio");
    Check(!p.shell->Frame(ZoneId::Right1).isVisible(), "a gaveta começa recolhida");
    p.shell->PointerAt(QPoint(p.shell->CenterRect().left() + 4, 300), false);
    DrawTest::PumpEventsFor(kSlideMs);
    p.Move("rasc", QPoint(p.shell->ZoneRect(ZoneId::Right1).center().x(), p.shell->ZoneRect(ZoneId::Right1).top() + 8),
           [&]() { Check(p.shell->Frame(ZoneId::Right1).isVisible(), "aparece enquanto se arrasta"); });
    Check(p.Spec().At(ZoneId::Right1).pieces.contains("rasc"), "recebe o painel");
    Check(p.shell->IsOpen(ZoneId::Right1), "e fica aberta para mostrar");
}

void TestRemembered() {
    std::cout << "[7] O arranjo é do usuário: copia a de fábrica, abre igual depois, e o traço chega" << std::endl;
    InterfaceSpec left;
    {
        Panels p("classico");
        p.Move("camadas", p.shell->CenterRect().center());
        p.Move("basico", p.RectOf("cor").center());
        left = p.Spec();
        Check(left.name != "Clássico" && left.based_on == "Clássico" && !left.IsFactory(), "virou uma cópia: " + left.name);
        Check(ChosenInterface() == PathFor(left.name), "que é a que abre da próxima vez");
    }
    Check(FindFactory("classico")->floating.empty(), "a de fábrica continua como era");
    Panels p(RequestedInterface());
    Check(p.Spec() == left, "abre com o mesmo arranjo");
    Check(p.shell->Floats().size() == 1 && p.window.GetLayerPanelWidget()->isVisible(), "com a janelinha no lugar");
    const qsizetype files = QDir(InterfacesFolder()).entryList({"*.interface"}).size();
    p.Move("basico", p.RectOf("mais").center());
    Check(QDir(InterfacesFolder()).entryList({"*.interface"}).size() == files, "mexer de novo não cria outra cópia");
    CanvasWidget& canvas = *p.window.GetCanvasWidget();
    const auto before = TestHash::HashCanvasPixels(*p.window.ActiveCanvas());
    const QPoint start = canvas.mapToGlobal(QPoint(60, canvas.height() - 120));
    Send(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
    Send(canvas, QEvent::MouseMove, start + QPoint(80, 20), Qt::LeftButton);
    Send(canvas, QEvent::MouseButtonRelease, start + QPoint(120, 30), Qt::NoButton);
    Check(DrawTest::WaitFor([&]() { return TestHash::HashCanvasPixels(*p.window.ActiveCanvas()) != before; }, kWaitMs),
          "o traço chega ao desenho");
    Shot(p.window, "7_reaberta");
}

void TestFile() {
    std::cout << "[8] Arquivo: vai e volta; o que não faz sentido é ignorado" << std::endl;
    InterfaceSpec spec = *FindFactory("classico");
    spec.factory_key.clear();
    spec.PlaceInTab("mais", "basico");
    spec.Float({"camadas", "cor"}, QRect(100, 80, 320, 500), true);
    spec.panel_heights["pinceis"] = 210;
    spec.firm_heights = {"pinceis"};
    const auto back = FromJson(ToJson(spec));
    Check(back && *back == spec, "volta igual");
    const auto wild = FromJson(R"({"formato":"draw-interface","versao":1,"zonas":{"direita1":{"ligada":true,
        "pecas":["cor"]}},"soltos":[{"pecas":["cor","tools","hist"],"largura":-4,"altura":9999999},{"pecas":[]}],
        "em_abas":["hist","cor","virus"],"alturas":{"cor":-3,"virus":5},"origem":{"hist":"marte"}})");
    Check(wild && wild->floating.size() == 1 && wild->floating[0].pieces == QStringList("hist"),
          "só painel, e nunca em dois lugares");
    Check(wild && wild->tabbed.isEmpty() && wild->homes.isEmpty() && wild->panel_heights.size() == 1, "o resto cai fora");
    Check(wild && wild->floating[0].rect.width() >= 100 && wild->floating[0].rect.height() < 20000, "tamanhos na faixa");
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
    TestFile();
    {
        Panels p("classico");
        TestBetweenColumns(p);
        TestTabs(p);
        TestLoose(p);
        TestColorTabs(p);
        TestSizes(p);
    }
    TestHiddenZones();
    TestRemembered();
    if (g_failures > 0) {
        std::cerr << "InterfacePanelsUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "InterfacePanelsUi: todos os testes passaram." << std::endl;
    return 0;
}
