// Interfaces por zonas (ui/interface/) na janela real. Sem pedido, a janela abre como sempre: mesmos
// painéis encaixados e mesmo tema. Com pedido, cada uma das quatro de fábrica monta com as peças de
// verdade dentro das zonas, sem sobrepor as fixas, e desenha; trocar de uma para outra não perde
// peça; bordas abrem com o ponteiro perto e nunca com o botão apertado; Tab recolhe e devolve; o
// arquivo .interface vai e volta igual e um arquivo ruim não derruba nada.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/color/color_wheel_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/document/history_panel_widget.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/document/doc_tab_bar.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include <QFrame>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <functional>
#include <iostream>
#include <map>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr int kWaitMs = 5000;
constexpr int kStrokeMoves = 6;
constexpr QSize kScreens[] = {{1366, 768}, {1920, 1080}};
int g_failures = 0;

void Check(bool ok, const QString& what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

bool WaitUntil(const std::function<bool()>& condition) {
    return DrawTest::WaitFor(condition, kWaitMs);
}

void Shot(QWidget& window, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        window.grab().save(QDir(folder).filePath(QStringLiteral("zonas_%1.png").arg(name)));
    }
}

void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, target.mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

void DrawStroke(StartMain& window) {
    CanvasWidget& canvas = *window.GetCanvasWidget();
    const QPointF start(canvas.width() * 0.4, canvas.height() * 0.4);
    Mouse(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
    for (int i = 1; i <= kStrokeMoves; ++i) {
        Mouse(canvas, QEvent::MouseMove, start + QPointF(12.0 * i, 5.0 * i), Qt::LeftButton);
    }
    Mouse(canvas, QEvent::MouseButtonRelease, start + QPointF(12.0 * kStrokeMoves, 5.0 * kStrokeMoves), Qt::NoButton);
}

void PressTab(StartMain& window) {
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QApplication::sendEvent(window.GetCanvasWidget(), &press);
    QApplication::processEvents();
}

QByteArray ThemeNow() {
    return ThemeStorage::Serialize(Theme::Active());
}

void TestNothingChangesWithoutRequest() {
    std::cout << "[1] Sem pedido (ou com pedido ruim) a janela abre como sempre" << std::endl;
    StartMain window;
    window.resize(kScreens[0]);
    QWidget* center = window.centralWidget();
    Check(InstallInterface(window, QString()) == nullptr, "pedido vazio não instala");
    Check(InstallInterface(window, "nao-existe") == nullptr, "pedido ruim não instala");
    window.show();
    QApplication::processEvents();
    Check(window.centralWidget() == center, "o centro é o mesmo");
    for (const char* name : {"DockTool", "DockColor", "DockLayer"}) {
        auto* dock = window.findChild<QDockWidget*>(name);
        Check(dock && dock->isVisible() && dock->widget(), QString("painel %1 no lugar").arg(name));
    }
    Check(!window.findChild<QWidget*>("zoneShell"), "nada das zonas foi criado");
    Shot(window, "0_sem_pedido");
}

void TestFileRoundTrip() {
    std::cout << "[2] O arquivo vai e volta igual; arquivo ruim é recusado com motivo" << std::endl;
    QTemporaryDir folder;
    for (const InterfaceSpec& factory : FactoryInterfaces()) {
        const QString path = folder.filePath(factory.factory_key + ".interface");
        Check(SaveInterface(path, factory), "grava " + factory.name);
        const auto loaded = LoadInterface(path);
        Check(loaded && loaded->SameDesign(factory) && loaded->name == factory.name, "volta igual: " + factory.name);
        Check(loaded && !loaded->IsFactory(), "do arquivo não vira de fábrica: " + factory.name);
    }
    QString error;
    Check(!FromJson("{ quebrado", &error) && !error.isEmpty(), "JSON quebrado");
    Check(!FromJson("{\"formato\":\"outra-coisa\",\"versao\":1}", &error), "formato de outro programa");
    const auto wild = FromJson(R"({"formato":"draw-interface","versao":1,"zonas":{"topo1":{"ligada":true,
        "tamanho":99999,"modo":"voa","pecas":["tools","tools","virus","menu"]},
        "base":{"ligada":true,"tamanho":-5,"pecas":["tools"]}}})");
    Check(wild && wild->At(ZoneId::Top1).pieces == QStringList({"tools", "menu"}), "peça repetida ou estranha sai");
    Check(wild && wild->At(ZoneId::Top1).size == kMaxBarPx && wild->At(ZoneId::Bottom).size == kMinBarPx,
          "tamanho preso na faixa");
    Check(wild && wild->At(ZoneId::Bottom).pieces.isEmpty(), "a mesma peça não fica em duas zonas");
}

void CheckZones(LiveShell& shell, const QString& where) {
    const InterfaceSpec& spec = shell.Spec();
    for (const ZoneId id : kAllZones) {
        const ZoneSpec& zone = spec.At(id);
        if (!zone.on) {
            continue;
        }
        const QString name = where + " " + ZoneName(id);
        Check(shell.rect().contains(shell.ZoneRect(id)), name + ": dentro da janela");
        Check(shell.Frame(id).Pieces().size() == static_cast<size_t>(zone.pieces.size()), name + ": todas as peças");
        if (zone.mode != ZoneMode::Fixed) {
            continue;
        }
        Check(!shell.ZoneRect(id).intersects(shell.CenterRect()), name + ": não cobre o desenho");
        for (const ZoneId other : kAllZones) {
            const bool both_fixed = other != id && spec.At(other).on && spec.At(other).mode == ZoneMode::Fixed;
            Check(!both_fixed || !shell.ZoneRect(id).intersects(shell.ZoneRect(other)),
                  name + ": não cobre " + ZoneName(other));
        }
    }
    Check(shell.CenterRect().width() > 300 && shell.CenterRect().height() > 300, where + ": sobra desenho");
}

void TestFactoryInterfaces(StartMain& window, LiveShell& shell) {
    std::cout << "[3] As quatro de fábrica montam, desenham e trocam entre si" << std::endl;
    for (const QSize& size : kScreens) {
        window.resize(size);
        for (const InterfaceSpec& spec : FactoryInterfaces()) {
            const QString where = QString("%1 em %2").arg(spec.name).arg(size.width());
            shell.SetSpec(spec);
            QApplication::processEvents();
            CheckZones(shell, where);
            const auto before = TestHash::HashCanvasPixels(*window.ActiveCanvas());
            DrawStroke(window);
            Check(WaitUntil([&]() { return TestHash::HashCanvasPixels(*window.ActiveCanvas()) != before; }),
                  where + ": o traço chega ao desenho");
            Shot(window, QString("%1_%2").arg(spec.factory_key).arg(size.width()));
        }
    }
    shell.SetSpec(*FindFactory("classico"));
    QApplication::processEvents();
    Check(window.GetLayerPanelWidget()->isVisible(), "camadas de volta depois de passar por todas");
    Check(window.GetToolPanelWidget()->isVisible(), "pincéis de volta depois de passar por todas");
    window.statusBar()->showMessage("aviso de teste");
    bool shown = false;
    for (const QStatusBar* bar : window.findChildren<QStatusBar*>()) {
        shown = shown || (bar->isVisible() && bar->currentMessage() == "aviso de teste");
    }
    Check(shown, "aviso da janela aparece na barra que está à vista");
}

void TestEdges(StartMain& window, LiveShell& shell) {
    std::cout << "[4] Bordas: abrem de perto, nunca com o botão apertado, e fecham ao sair" << std::endl;
    shell.SetSpec(*FindFactory("imersivo"));
    QApplication::processEvents();
    const QPoint middle = shell.CenterRect().center();
    const QPoint left_edge(shell.CenterRect().left() + 5, middle.y());
    Check(!shell.Frame(ZoneId::Left1).isVisible(), "começa escondida");
    Check(shell.CenterRect() == shell.rect(), "o desenho ocupa a janela toda");
    shell.PointerAt(left_edge, true);
    Check(!shell.IsOpen(ZoneId::Left1), "riscando na beirada não abre");
    shell.PointerAt(left_edge, false);
    Check(shell.IsOpen(ZoneId::Left1), "chegando perto abre");
    Check(WaitUntil([&]() { return shell.Frame(ZoneId::Left1).geometry() == shell.ZoneRect(ZoneId::Left1); }),
          "desliza até o lugar");
    Shot(window, "imersivo_aberto");
    shell.PointerAt(middle, false);
    Check(WaitUntil([&]() { return !shell.Frame(ZoneId::Left1).isVisible(); }), "fecha depois de sair");
}

void TestTabAndPanels(StartMain& window, LiveShell& shell) {
    std::cout << "[5] Tab recolhe e devolve; painel estreito abre ao lado e volta" << std::endl;
    shell.SetSpec(*FindFactory("essencial"));
    QApplication::processEvents();
    const QRect center = shell.CenterRect();
    PressTab(window);
    Check(shell.IsImmersive() && shell.CenterRect() == shell.rect(), "Tab recolhe tudo");
    Check(!window.GetLayerPanelWidget()->isVisible(), "camadas recolhidas");
    PressTab(window);
    Check(!shell.IsImmersive() && shell.CenterRect() == center, "segundo Tab devolve igual");
    QToolButton* button = nullptr;
    for (const ZoneFrame::ShownPiece& piece : shell.Frame(ZoneId::Right2).Pieces()) {
        if (piece.id == "hist") {
            button = qobject_cast<QToolButton*>(piece.widget.data());
        }
    }
    Check(button != nullptr, "histórico é um botão na coluna estreita");
    if (!button) {
        return;
    }
    button->click();
    QApplication::processEvents();
    Check(window.GetHistoryPanelWidget()->isVisible(), "o botão abre o histórico de verdade");
    Shot(window, "essencial_historico");
    button->click();
    QApplication::processEvents();
    Check(!shell.OpenPanel() && !window.GetHistoryPanelWidget()->isVisible(), "o segundo clique fecha");
    // Pelo menu Painéis da janela: não ressuscita o painel encaixado, abre por cima.
    window.findChild<QDockWidget*>("DockHistory")->toggleViewAction()->trigger();
    Check(WaitUntil([&]() { return shell.OpenPanel() != nullptr; }), "o menu Painéis abre por cima");
}

void TestHideWhilePainting(StartMain& window, LiveShell& shell) {
    std::cout << "[6] Esconder tudo enquanto pinta" << std::endl;
    InterfaceSpec spec = *FindFactory("essencial");
    spec.hide_while_painting = true;
    shell.SetSpec(spec);
    QApplication::processEvents();
    CanvasWidget& canvas = *window.GetCanvasWidget();
    const QPointF at(canvas.width() * 0.5, canvas.height() * 0.5);
    Mouse(canvas, QEvent::MouseButtonPress, at, Qt::LeftButton);
    Check(WaitUntil([&]() { return !shell.Frame(ZoneId::Right1).isVisible(); }), "some ao encostar");
    Mouse(canvas, QEvent::MouseButtonRelease, at, Qt::NoButton);
    Check(WaitUntil([&]() {
              return shell.Frame(ZoneId::Right1).isVisible() &&
                     shell.Frame(ZoneId::Right1).geometry() == shell.ZoneRect(ZoneId::Right1);
          }), "volta ao soltar");
}

// O programa abre pequeno e depois maximiza: os nomes das ferramentas saem e voltam, e a coluna tem de
// acompanhar na mesma hora.
void TestNarrowToolsGrow(StartMain& window, LiveShell& shell) {
    std::cout << "[11] Coluna de ferramentas estreita quando a janela cresce" << std::endl;
    InterfaceSpec spec = *FindFactory("essencial");
    spec.At(ZoneId::Left1).size = kMinColumnPx;
    spec.Place("pinceis", ZoneId::Left2);   // a paleta na largura mínima dela
    spec.At(ZoneId::Left2).size = kNarrowColumnPx;
    spec.At(ZoneId::Left2).mode = ZoneMode::Fixed;
    shell.SetSpec(spec);
    const ZoneFrame& tools = shell.Frame(ZoneId::Left1);
    for (const QSize& size : {QSize(1366, 500), QSize(1920, 1040), QSize(1366, 500), QSize(1920, 1040)}) {
        window.resize(size);
        QApplication::processEvents();
        Check(tools.width() == tools.Thickness(), QString("%1x%2: a coluna tem %3 px e pede %4 px")
                  .arg(size.width()).arg(size.height()).arg(tools.width()).arg(tools.Thickness()));
        for (const QScrollArea* area : shell.findChildren<QScrollArea*>()) {
            Check(!area->isVisible() || area->horizontalScrollBar()->maximum() == 0, QString("%1x%2: nada rola para o lado (%3, %4 em %5)").arg(size.width()).arg(size.height()).arg(area->parentWidget()->objectName()).arg(area->widget()->minimumSizeHint().width()).arg(area->viewport()->width()));
        }
        Check(tools.ToolNamesDropped() == (size.height() < 600), "os nomes só saem na janela baixa");
    }
}

void TestViewSwitches(StartMain& window, LiveShell& shell) {
    std::cout << "[12] P&B, réguas e guias na barra da vista" << std::endl;
    shell.SetSpec(*FindFactory("estudio"));
    QApplication::processEvents();
    const ZoneFrame& bar = shell.Frame(ZoneId::Float);
    const auto button = [&bar](const QString& name) -> QToolButton* {
        for (QToolButton* each : bar.findChildren<QToolButton*>()) {
            if (each->text() == name) {
                return each;
            }
        }
        return nullptr;
    };
    for (const auto& [name, command] : {std::pair("P&&B", "ActionViewGrayscale"), std::pair("Réguas", "actionMostrarReguas"),
                                        std::pair("Guias", "actionMostrarGuias")}) {
        QToolButton* each = button(QString::fromUtf8(name));
        auto* action = window.findChild<QAction*>(command);
        Check(each && action && each->isVisible() && each->isChecked() == action->isChecked(), QString("%1 está na barra").arg(name));
        if (!each || !action) {
            continue;
        }
        const bool before = action->isChecked();
        each->click();
        Check(action->isChecked() != before && each->isChecked() != before, QString("%1: o botão muda o menu").arg(name));
        action->trigger();
        Check(each->isChecked() == before, QString("%1: o menu muda o botão").arg(name));
    }
    CanvasWidget& canvas = *window.GetCanvasWidget();
    if (QToolButton* gray = button("P&&B")) {
        gray->click();
        Check(canvas.IsGrayscaleView(), "o desenho aparece em preto e branco");
        window.findChild<QAction*>("actionMostrarReguas")->trigger();
        QApplication::processEvents();
        Shot(window, "vista_ligados");
        window.findChild<QAction*>("actionMostrarReguas")->trigger();
        gray->click();
        Check(!canvas.IsGrayscaleView(), "e volta às cores");
    }
}

void TestStudioBar(StartMain& window, LiveShell& shell) {
    std::cout << "[8] Barra do Estúdio: estabilizador e muitas abas" << std::endl;
    window.resize(kScreens[1]);
    shell.SetSpec(*FindFactory("estudio"));
    ToolPanelWidget& panel = *window.GetToolPanelWidget();
    panel.SelectTool(ToolId::Brush);
    QApplication::processEvents();
    QComboBox* level = nullptr;
    for (QComboBox* combo : shell.Frame(ZoneId::Top1).findChildren<QComboBox*>()) {
        level = combo->property("zoneCombo").toBool() ? combo : level;
    }
    Check(level != nullptr, "a lista do estabilizador está na barra");
    if (!level) {
        return;
    }
    level->setCurrentIndex(9);
    Check(static_cast<int>(panel.CurrentParams().stabilizer) == 9, "a lista da barra muda o estabilizador");
    panel.SetStabilizerLevel(2);
    Check(level->currentIndex() == 2, "e acompanha quem o muda por fora");
    Shot(window, "barra_estudio");
    auto* tabs = window.findChild<DocTabBar*>("DocTabBar");
    const int documents = tabs->count();
    const QSignalBlocker quiet(tabs);
    for (int i = 0; i < 9; ++i) {
        tabs->addTab(QString("Desenho %1.draw").arg(i));
    }
    QApplication::processEvents();
    const auto* arrow = tabs->findChild<QToolButton*>("ScrollRightButton");
    Check(arrow && arrow->isVisible(), "muitas abas: aparecem as setas");
    for (const ZoneFrame::ShownPiece& piece : shell.Frame(ZoneId::Top1).Pieces()) {
        Check(piece.shown || piece.idle, piece.id + " continua na barra com muitas abas");
    }
    Check(tabs->width() > shell.width() / 3, QString("sem favoritos, a sobra é das abas (%1 px)").arg(tabs->width()));
    Shot(window, "barra_estudio_abas");
    while (tabs->count() > documents) {
        tabs->removeTab(tabs->count() - 1);
    }
}

void TestOldStudioCopy() {
    std::cout << "[9] Cópia antiga do Estúdio ganha a barra nova; barra arrumada fica como está" << std::endl;
    const QByteArray start = R"({"formato":"draw-interface","versao":1,%1"zonas":{"topo1":{"ligada":true,"pecas":[%2]}}})";
    const QString old_bar = R"("menub","abas","esp1","tam","opa","esp2","interface","desf","imers")";
    const auto bar = [&](const QString& revision, const QString& pieces) {
        return FromJson(QString::fromUtf8(start).arg(revision, pieces).toUtf8())->At(ZoneId::Top1).pieces;
    };
    Check(bar("", old_bar) == FindFactory("estudio")->At(ZoneId::Top1).pieces, "a de antes vira a nova");
    Check(bar("\"revisao\":1,", old_bar).size() == 9, "quem tirou as peças de propósito não as ganha de volta");
    Check(bar("", R"("menub","tam")") == QStringList({"menub", "tam"}), "barra própria não muda");
}

void TestHiddenColumnHeight(StartMain& window, LiveShell& shell) {
    std::cout << "[10] Imersivo: coluna com painéis usa a altura que há" << std::endl;
    InterfaceSpec spec = *FindFactory("estudio");
    for (ZoneSpec& zone : spec.zones) {
        zone.mode = ZoneMode::Edge;
    }
    shell.SetSpec(spec);
    QApplication::processEvents();
    for (const ZoneId id : {ZoneId::Left2, ZoneId::Right1}) {
        Check(shell.ZoneRect(id).height() > shell.height() * 0.8, ZoneName(id) + ": alta");
        Check(shell.rect().contains(shell.ZoneRect(id)), ZoneName(id) + ": dentro da janela");
    }
    shell.PointerAt(QPoint(5, shell.height() / 2), false);
    Check(WaitUntil([&]() { return shell.Frame(ZoneId::Left2).geometry() == shell.ZoneRect(ZoneId::Left2); }),
          "a coluna de painéis abre inteira");
    Shot(window, "imersivo_paineis");
    const ZoneFrame& column = shell.Frame(ZoneId::Left2);
    const auto pull = [&](const char* name, int by) {
        auto* strip = column.findChild<QWidget*>(name);
        Check(strip && strip->isVisible(), QString("há a beirada %1").arg(name));
        const QPointF from = strip->rect().center();
        const QPointF to = strip->mapToGlobal(from) + QPointF(0, by);
        Mouse(*strip, QEvent::MouseButtonPress, from, Qt::LeftButton);
        Mouse(*strip, QEvent::MouseMove, strip->mapFromGlobal(to), Qt::LeftButton);
        Mouse(*strip, QEvent::MouseButtonRelease, strip->mapFromGlobal(to), Qt::NoButton);
        QApplication::processEvents();
    };
    const QRect tall = shell.ZoneRect(ZoneId::Left2);
    pull("columnTopStrip", 100);
    const QRect lower = shell.ZoneRect(ZoneId::Left2);
    Check(std::abs(lower.top() - (tall.top() + 100)) <= 6 && lower.height() < tall.height(), "a beirada de cima segue a mão");
    pull("columnBottomStrip", 60);
    const QRect grown = shell.ZoneRect(ZoneId::Left2);
    Check(std::abs(grown.bottom() - (lower.bottom() + 60)) <= 6, "a de baixo também");
    Check(shell.Spec().At(ZoneId::Left2).height == grown.height(), "e a altura fica guardada");
    const auto copy = FromJson(ToJson(shell.Spec()));
    Check(copy && copy->At(ZoneId::Left2).height == grown.height(), "no arquivo também");
    pull("columnBottomStrip", -5000);
    Check(shell.ZoneRect(ZoneId::Left2).height() == kMinLooseColumnHeightPx, "não some de tão baixa");
    Check(!column.findChild<QWidget*>("columnTopStrip")->isHidden(), "e dá para puxar de volta");
}

// Usar as zonas não pode custar o arranjo de painéis de quem volta para a janela de sempre.
struct DockPicture {
    std::map<QString, QRect> places;
    uint16_t visible_components = 0;
    std::vector<uint8_t> state;
    bool operator==(const DockPicture&) const = default;
};

DockPicture PictureOf(StartMain& window) {
    DockPicture picture;
    for (const QDockWidget* dock : window.AllDocks()) {
        picture.places[dock->objectName()] = dock->isVisible() ? dock->geometry() : QRect();
    }
    const WorkspaceProfile& profile = *window.ProfileStore().ActiveProfile();
    picture.visible_components = profile.visible_components;
    picture.state = profile.layout.qt_window_state;
    return picture;
}

void TestColorChip(StartMain& window, LiveShell& shell) {
    std::cout << "[cor] a bolinha no pé das ferramentas" << std::endl;
    window.resize(1600, 1000);
    shell.SetSpec(*FindFactory("estudio"));
    QApplication::processEvents();
    auto* chip = window.findChild<QAbstractButton*>("zoneColorChip");
    Check(chip && chip->isVisible(), "aparece na coluna das ferramentas");
    if (!chip) {
        return;
    }
    const auto middle = [chip]() { return QColor(chip->grab().toImage().pixelColor(chip->rect().center())); };
    emit window.GetColorWheelWidget()->colorChanged(Color32(20, 140, 90, 255));
    QApplication::processEvents();
    Check(middle() == QColor(20, 140, 90), "mostra a cor em uso");

    ColorWheelWidget& wheel = *window.GetColorWheelWidget();
    wheel.SetPaletteColors(Color32(200, 30, 30, 255), Color32(30, 30, 200, 255), false);
    chip->click();
    auto* popup = window.findChild<QFrame*>("colorChipPopup");
    auto* mine = popup ? popup->findChild<ColorWheelWidget*>() : nullptr;
    Check(mine && popup->isVisible() && mine->CurrentColor() == wheel.CurrentColor(), "o clique abre a roda com a mesma cor");
    if (!mine) {
        return;
    }
    mine->StepColor(90, 0, 0);
    Check(wheel.CurrentColor() == mine->CurrentColor() && wheel.CurrentColor() != Color32(200, 30, 30, 255), "escolher ali troca a cor do programa");
    const Color32 first = wheel.PrimaryColor();
    mine->SwapColors();
    Check(wheel.IsSecondaryActive() && wheel.PrimaryColor() == first && wheel.CurrentColor() == Color32(30, 30, 200, 255),
          "trocar com a segunda cor não perde a primeira");
    mine->ToggleTransparent();
    Check(wheel.IsTransparentActive(), "transparente também");
    mine->ToggleTransparent();
    Check(!wheel.IsTransparentActive() && wheel.CurrentColor() == Color32(30, 30, 200, 255), "e volta");
    Shot(window, "cor");
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        popup->grab().save(QDir(folder).filePath("zonas_cor_roda.png"));
    }
    popup->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    Check(!window.findChild<QFrame*>("colorChipPopup"), "fechada, a roda sai da memória");
    wheel.SwapColors();

    window.resize(1024, 560);
    QApplication::processEvents();
    Check(!chip->isVisible(), "sem altura, some em vez de empurrar as ferramentas");
    window.resize(1600, 1000);
}

void TestDockLayoutSurvives() {
    std::cout << "[7] Abrir por zonas, mexer em tudo e fechar não toca no arranjo de painéis gravado" << std::endl;
    DockPicture before;
    {
        StartMain window;
        window.show();
        window.findChild<QDockWidget*>("DockScratchpad")->hide();
        window.resizeDocks({window.findChild<QDockWidget*>("DockLayer")}, {340}, Qt::Horizontal);
        DrawTest::PumpEventsFor(400);   // passa do atraso da gravação do layout
        window.close();
        before = PictureOf(window);
    }
    {
        StartMain window;
        window.show();
        DrawTest::PumpEventsFor(400);
        before = PictureOf(window);   // como a janela de sempre se apresenta com esse arranjo
        window.close();
    }
    Check(before.places["DockScratchpad"].isNull() && !before.places["DockLayer"].isNull(), "arranjo de partida");
    {
        StartMain window;
        LiveShell* shell = InstallInterface(window, "imersivo");
        window.show();
        QApplication::processEvents();
        const QSize size = window.size();
        for (const InterfaceSpec& spec : FactoryInterfaces()) {
            shell->SetSpec(spec);
            window.resize(window.width() - 20, window.height());
            QApplication::processEvents();
        }
        window.resize(size);   // painel encaixado muda de largura com a janela: compara no mesmo tamanho
        PressTab(window);
        window.ArrangeDocksAsFactory();
        DrawTest::PumpEventsFor(400);
        window.close();
        Check(PictureOf(window).state == before.state, "o perfil guarda o mesmo arranjo");
        Check(PictureOf(window).visible_components == before.visible_components, "e a mesma visibilidade");
    }
    StartMain window;
    window.show();
    DrawTest::PumpEventsFor(400);
    for (const auto& [name, place] : before.places) {
        const QRect now = PictureOf(window).places[name];
        Check(now.isNull() == place.isNull(), name + ": mesma visibilidade na volta");
        Check(now.width() == place.width(), QString("%1: mesma largura (%2 e %3)").arg(name).arg(now.width()).arg(place.width()));
    }
    Check(!window.findChild<QWidget*>("zoneShell"), "voltou a janela de sempre");
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir temp_home;
    for (const char* variable : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(variable, temp_home.path().toUtf8());
    }
    qputenv("DRAW_ROOM_SERVER", "http://127.0.0.1:9");   // o teste nunca fala com o servidor de verdade
    QApplication app(argc, argv);
    InstallAppAppearance();
    TestFileRoundTrip();
    TestOldStudioCopy();
    TestNothingChangesWithoutRequest();
    {
        const QByteArray theme = ThemeNow();
        StartMain window;
        window.resize(kScreens[0]);
        const QString style = window.styleSheet();
        LiveShell* shell = InstallInterface(window, "essencial");
        Check(shell != nullptr, "instala a pedida");
        if (shell) {
            window.show();
            QApplication::processEvents();
            TestFactoryInterfaces(window, *shell);
            TestEdges(window, *shell);
            TestTabAndPanels(window, *shell);
            TestHideWhilePainting(window, *shell);
            TestStudioBar(window, *shell);
            TestViewSwitches(window, *shell);
            TestNarrowToolsGrow(window, *shell);
            TestHiddenColumnHeight(window, *shell);
            TestColorChip(window, *shell);
        }
        Check(ThemeNow() == theme && window.styleSheet() == style, "o tema não mudou");
    }
    TestDockLayoutSurvives();
    if (g_failures > 0) {
        std::cerr << "InterfaceZonesUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "InterfaceZonesUi: todos os testes passaram." << std::endl;
    return 0;
}
