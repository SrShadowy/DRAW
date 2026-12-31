// F67 — o alfinete: prender uma gaveta ou uma barra da borda, soltar, e o que fica guardado; e as
// réguas livres com as gavetas abertas.
#include "../src/ui/canvas/canvas_rulers.hpp"
#include "../src/ui/canvas/canvas_sheet_guide_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_spec.hpp"
#include "event_wait.hpp"
#include <QApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <functional>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr int kWaitMs = 5000;
constexpr int kAwayMs = 1500;   // mais que o tempo que uma gaveta solta leva para se recolher
int failures = 0;

void Check(bool ok, const QString& what) {
    std::cout << (ok ? "  ok: " : "  FALHOU: ") << what.toStdString() << std::endl;
    failures += ok ? 0 : 1;
}

bool WaitUntil(const std::function<bool()>& condition, int ms = kWaitMs) {
    return DrawTest::WaitFor(condition, ms);
}

void Shot(QWidget& window, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        window.grab().save(QDir(folder).filePath("alfinete_" + name + ".png"));
    }
}

QToolButton* PinOf(const LiveShell& shell, ZoneId id) {
    for (const char* name : {"panelPin", "zonePin"}) {
        for (QToolButton* pin : shell.Frame(id).findChildren<QToolButton*>(name)) {
            // À vista na zona: a caixa da interface anterior já saiu, mas o Qt a apaga depois.
            if (pin->isVisibleTo(&shell.Frame(id))) {
                return pin;
            }
        }
    }
    return nullptr;
}

void Open(LiveShell& shell, ZoneId id) {
    const QRect zone = shell.ZoneRect(id);
    const QRect center = shell.CenterRect();
    const QPoint edge = IsHorizontal(id) ? QPoint(zone.center().x(), center.top() + 2)
                        : IsLeftSide(id) ? QPoint(center.left() + 2, center.center().y())
                                         : QPoint(center.right() - 2, center.center().y());
    shell.PointerAt(edge, false);
    WaitUntil([&]() { return shell.Frame(id).geometry() == zone; });
}

// Prende, afasta a caneta, confere que ficou; solta, e confere que some.
void PinAndRelease(LiveShell& shell, ZoneId id, const QString& where) {
    const QPoint far_away = shell.CenterRect().center();
    Open(shell, id);
    QToolButton* pin = PinOf(shell, id);
    const auto area = [&]() { return pin ? QRect(pin->mapTo(&shell.Frame(id), QPoint(0, 0)), pin->size()) : QRect(); };
    Check(pin && !pin->isChecked(), where + ": o alfinete aparece solto");
    Check(WaitUntil([&]() { return shell.Frame(id).rect().contains(area()); }), where + ": e inteiro na zona");
    Shot(shell, where);
    if (!pin) {
        return;
    }
    pin->click();
    shell.PointerAt(far_away, false);
    Check(!WaitUntil([&]() { return !shell.Frame(id).isVisible(); }, kAwayMs), where + ": presa, fica com a caneta longe");
    Check(pin->isChecked() && shell.rect().contains(shell.Frame(id).geometry()), where + ": e inteira na janela");
    pin->click();
    Check(shell.Frame(id).isVisible() && !pin->isChecked(), where + ": soltar não some debaixo da mão");
    shell.PointerAt(shell.CenterRect().center(), false);
    Check(WaitUntil([&]() { return !shell.Frame(id).isVisible(); }), where + ": solta, volta a sumir");
}

void TestDrawers(StartMain& window, LiveShell& shell) {
    std::cout << "[1] Gavetas do Estúdio" << std::endl;
    PinAndRelease(shell, ZoneId::Left2, "esquerda");
    PinAndRelease(shell, ZoneId::Right1, "direita");
    const int whole = shell.CenterRect().width();
    Open(shell, ZoneId::Right1);
    PinOf(shell, ZoneId::Right1)->click();
    Check(shell.CenterRect().width() == whole - shell.ZoneRect(ZoneId::Right1).width(), "presa, o desenho fica ao lado");
    const auto copy = FromJson(ToJson(shell.Spec()));
    Check(copy && copy->At(ZoneId::Right1).pinned && copy->At(ZoneId::Right1).mode == ZoneMode::Drawer,
          "o arquivo guarda que está presa e que é gaveta");
    for (const ThemeSpec& theme : {ThemePresets::DrawDark(), ThemePresets::DrawLight()}) {
        Theme::SetActive(theme);
        Theme::ApplyToOpenApplication();
        QApplication::processEvents();
        Shot(window, "estudio_" + QString(theme.colors.surface.window).remove('#'));
    }
}

void TestFixedColumn(LiveShell& shell) {
    std::cout << "[2] Coluna que nasceu fixa" << std::endl;
    shell.SetSpec(*FindFactory("classico"));
    QApplication::processEvents();
    QToolButton* pin = PinOf(shell, ZoneId::Right1);
    Check(pin && pin->isChecked(), "já aparece presa");
    Check(!PinOf(shell, ZoneId::Top1) && !PinOf(shell, ZoneId::Left1), "menu e ferramentas fixas não têm alfinete");
    if (!pin) {
        return;
    }
    pin->click();
    shell.PointerAt(shell.CenterRect().center(), false);
    Check(WaitUntil([&]() { return !shell.Frame(ZoneId::Right1).isVisible(); }), "solta, vira gaveta e some");
}

void TestEdges(StartMain& window, LiveShell& shell) {
    std::cout << "[3] Bordas do Imersivo" << std::endl;
    shell.SetSpec(*FindFactory("imersivo"));
    QApplication::processEvents();
    PinAndRelease(shell, ZoneId::Top1, "barra de cima");
    PinAndRelease(shell, ZoneId::Left1, "ferramentas");
    PinAndRelease(shell, ZoneId::Right1, "painéis");
    for (const ZoneId id : {ZoneId::Top1, ZoneId::Left1}) {
        Open(shell, id);
        PinOf(shell, id)->click();
    }
    QApplication::processEvents();
    Shot(window, "imersivo");
}

void TestTab(LiveShell& shell) {
    std::cout << "[4] Tab no Estúdio: cada situação tem o seu alfinete" << std::endl;
    shell.SetSpec(*FindFactory("estudio"));
    shell.ToggleImmersive();
    QApplication::processEvents();
    PinAndRelease(shell, ZoneId::Top1, "barra de cima");
    Open(shell, ZoneId::Top1);
    PinOf(shell, ZoneId::Top1)->click();
    shell.ToggleImmersive();
    Check(!PinOf(shell, ZoneId::Top1) && shell.Spec().At(ZoneId::Top1).mode == ZoneMode::Fixed, "fora do Tab a barra é a de sempre");
    shell.ToggleImmersive();
    Check(shell.Frame(ZoneId::Top1).isVisible() && !shell.Frame(ZoneId::Left1).isVisible(), "no próximo Tab ela continua presa");
    shell.ToggleImmersive();
}

void SendMouse(QWidget& target, QEvent::Type type, const QPoint& pos, Qt::MouseButtons buttons) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, target.mapToGlobal(pos), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

void TestRulers(StartMain& window, LiveShell& shell) {
    std::cout << "[5] Réguas com o que abre por cima do desenho" << std::endl;
    CanvasWidget& canvas = *window.GetCanvasWidget();
    auto* rulers = canvas.findChild<CanvasRulers*>();
    Check(canvas.GetCanvas() != nullptr, "há um desenho aberto");
    const auto area = [&](Qt::Orientation side) {
        const QWidget* strip = rulers->Strip(side);
        return QRect(strip->mapTo(&shell, QPoint(0, 0)), strip->size());
    };
    for (const char* key : {"estudio", "essencial", "imersivo"}) {
        shell.SetSpec(*FindFactory(key));
        QApplication::processEvents();
        const QRect before = shell.ZoneRect(ZoneId::Left2);
        rulers->SetShown(true);
        QApplication::processEvents();
        for (const ZoneId id : kAllZones) {
            const bool over = shell.Spec().At(id).on && shell.Spec().At(id).ModeInUse() != ZoneMode::Fixed;
            Check(!over || (!shell.ZoneRect(id).intersects(area(Qt::Horizontal)) && !shell.ZoneRect(id).intersects(area(Qt::Vertical))),
                  QString("%1: %2 não cobre as réguas").arg(key, ZoneName(id)));
        }
        rulers->SetShown(false);
        QApplication::processEvents();
        Check(shell.ZoneRect(ZoneId::Left2) == before, QString("%1: sem réguas, tudo no lugar de sempre").arg(key));
    }
    shell.SetSpec(*FindFactory("estudio"));
    rulers->SetShown(true);
    QApplication::processEvents();
    Open(shell, ZoneId::Left2);
    Shot(window, "reguas_estudio");
    Check(shell.IsOpen(ZoneId::Left2), "a gaveta abre com a régua à vista");
    QWidget& left = *rulers->Strip(Qt::Vertical);
    const QPoint start(left.width() / 2, left.height() / 2);
    Check(shell.childAt(left.mapTo(&shell, start)) == &left, "e o toque na régua chega nela");
    SendMouse(left, QEvent::MouseButtonPress, start, Qt::LeftButton);
    Check(!shell.IsOpen(ZoneId::Left2), "puxar da régua recolhe a gaveta");
    const QPoint middle = left.mapFrom(&canvas, canvas.rect().center());
    SendMouse(left, QEvent::MouseMove, middle, Qt::LeftButton);
    SendMouse(left, QEvent::MouseButtonRelease, middle, Qt::NoButton);
    Check(CanvasSheetGuideHandler::Guides(canvas).vertical.size() == 1, "e a guia nasce no desenho");
    rulers->SetShown(false);
}

// Como o Essencial de fábrica era antes de o pincel ir para a barra.
InterfaceSpec OldEssential() {
    InterfaceSpec old = *FindFactory("essencial");
    old.At(ZoneId::Top1).pieces = QStringList{"menu", "esp1", "abas", "esp2", "interface", "imers"};
    old.At(ZoneId::Top2).pieces = QStringList{"desf", "tam", "opa", "suav"};
    old.At(ZoneId::Left2) = FindFactory("classico")->At(ZoneId::Top3);
    old.At(ZoneId::Left2).on = false;
    old.At(ZoneId::Left2).pieces.clear();
    old.At(ZoneId::Right2).pieces = QStringList{"pinceis", "basico", "mais", "hist", "rasc", "naveg"};
    return old;
}

QByteArray WithRevision(const InterfaceSpec& spec, int revision) {
    QJsonObject root = QJsonDocument::fromJson(ToJson(spec)).object();
    root["revisao"] = revision;
    return QJsonDocument(root).toJson();
}

void TestStabilizerInAll() {
    std::cout << "[6] Estabilizador nas barras, também em cópia antiga" << std::endl;
    for (const auto& [key, zone] : {std::pair("estudio", ZoneId::Top1), {"essencial", ZoneId::Top2}, {"imersivo", ZoneId::Top1}}) {
        Check(FindFactory(key)->At(zone).pieces.contains("suav"), QString("%1 tem").arg(key));
    }
    InterfaceSpec old = OldEssential();
    old.At(ZoneId::Top2).pieces = QStringList{"desf", "tam", "opa"};
    Check(FromJson(ToJson(old))->At(ZoneId::Top2).pieces.size() == 3, "quem o tirou não o ganha de volta");
    Check(FromJson(WithRevision(old, 1))->At(ZoneId::Top2).pieces.contains("suav"), "cópia de antes ganha");
}

void TestOldEssentialCopy() {
    std::cout << "[7] Cópia antiga do Essencial: o pincel vai para cima e os ajustes para o lado dele" << std::endl;
    const InterfaceSpec& factory = *FindFactory("essencial");
    const InterfaceSpec fresh = *FromJson(WithRevision(OldEssential(), 2));
    for (const ZoneId id : {ZoneId::Top1, ZoneId::Top2, ZoneId::Left2, ZoneId::Right2}) {
        Check(fresh.At(id).pieces == factory.At(id).pieces, ZoneName(id) + ": como a de fábrica");
    }
    Check(fresh.At(ZoneId::Left2).on && fresh.At(ZoneId::Left2).mode == ZoneMode::Drawer, "a gaveta nova vem ligada");
    InterfaceSpec mine = OldEssential();
    mine.At(ZoneId::Right2).pieces = QStringList{"pinceis", "hist"};
    const InterfaceSpec kept = *FromJson(WithRevision(mine, 2));
    Check(kept.At(ZoneId::Right2).pieces.size() == 2 && !kept.At(ZoneId::Left2).on, "coluna arrumada pela pessoa não muda");
    InterfaceSpec doubled = OldEssential();
    doubled.At(ZoneId::Float).pieces.append("atual");
    const InterfaceSpec single = *FromJson(WithRevision(doubled, 2));
    Check(!single.At(ZoneId::Top2).pieces.contains("atual"), "peça que já está em outro lugar não se repete");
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
    TestStabilizerInAll();
    TestOldEssentialCopy();
    StartMain window;
    LiveShell* shell = InstallInterface(window, "estudio");
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();
    if (shell) {
        TestDrawers(window, *shell);
        TestFixedColumn(*shell);
        TestEdges(window, *shell);
        TestTab(*shell);
        TestRulers(window, *shell);
    }
    Check(shell != nullptr, "a interface foi montada");
    std::cout << (failures ? "falhas: " + std::to_string(failures) : std::string("todos os testes passaram")) << std::endl;
    return failures ? 1 : 0;
}
