// Painéis móveis fora do caminho feliz, na janela real. A regra que não pode quebrar: cada painel existe
// uma vez só, está dentro do lugar que a interface diz, e o arquivo gravado volta igual.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/drop_map.hpp"
#include "../src/ui/interface/float_frame.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/layers/layer_panel_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "event_wait.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <iostream>
#include <random>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr QSize kWindow(1500, 950);
constexpr int kWaitMs = 3000;
constexpr int kSteps = 150;            // por interface
constexpr unsigned kSeed = 20261231;   // fixa: a falha se repete
constexpr int kSettledMs = 350;        // passa da espera da janelinha antes de avisar que parou
int g_failures = 0;

void Check(bool ok, const QString& what) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FALHOU: " << what.toStdString() << std::endl;
    }
}

const QStringList& Movable() {
    static const QStringList ids{"pinceis", "estab", "basico", "mais", "rasc", "cor", "camadas", "hist", "naveg", "recentes"};
    return ids;
}

void Settle() {
    QApplication::processEvents();
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
}

struct Open {
    StartMain window;
    LiveShell* shell = nullptr;

    explicit Open(const QString& request, const QSize& size = kWindow) {
        window.resize(size);
        shell = InstallInterface(window, request);
        window.show();
        Settle();
    }
};

int TimesListed(const InterfaceSpec& spec, const QString& id) {
    qsizetype times = 0;
    for (const ZoneSpec& zone : spec.zones) {
        times += zone.pieces.count(id);
    }
    for (const FloatingGroup& group : spec.floating) {
        times += group.pieces.count(id);
    }
    return static_cast<int>(times);
}

// O painel que a tela diz mostrar está mesmo dentro da caixa dele.
int TimesShown(const LiveShell& shell, const QString& id) {
    int times = 0;
    const auto count = [&](const std::vector<ZoneFrame::ShownPiece>& pieces) {
        for (const ZoneFrame::ShownPiece& piece : pieces) {
            times += piece.id == id && piece.widget && (piece.as_button || !piece.widget->findChildren<QWidget*>().isEmpty());
        }
    };
    for (const ZoneId zone : kAllZones) {
        count(shell.Frame(zone).Pieces());
    }
    for (const FloatFrame* frame : shell.Floats()) {
        count(frame->Pieces());
    }
    return times;
}

void CheckWhole(const LiveShell& shell, const QString& when) {
    const InterfaceSpec& spec = shell.Spec();
    for (const QString& id : Movable()) {
        Check(TimesListed(spec, id) <= 1, id + " em dois lugares " + when);
        Check(TimesShown(shell, id) == (spec.Shows(id) ? 1 : 0), id + " na tela diferente da interface " + when);
    }
    Check(shell.Floats().size() == spec.floating.size(), "janelinhas a mais ou a menos " + when);
    InterfaceSpec saved = spec;
    saved.factory_key.clear();
    const auto back = FromJson(ToJson(saved));
    Check(back && *back == saved, "o arquivo não volta igual " + when);
}

void RandomStep(Open& open, std::mt19937& random) {
    const auto pick = [&random](int count) { return static_cast<int>(random() % static_cast<unsigned>(count)); };
    LiveShell& shell = *open.shell;
    const QString id = Movable()[pick(static_cast<int>(Movable().size()))];
    const QPoint anywhere(pick(shell.width()), pick(shell.height()));
    switch (pick(10)) {
    case 0:
        shell.FloatPanels({id}, QRect(anywhere, QSize(150 + pick(400), 100 + pick(500))), pick(4) == 0);
        break;
    case 1:
        shell.ReturnPanels({id});
        break;
    case 2:
        shell.ResizeColumn(ZoneId::Right1, pick(600));
        break;
    case 3:
        shell.ToggleImmersive();
        break;
    case 4:
        if (!shell.Floats().empty()) {
            const FloatFrame* frame = shell.Floats()[static_cast<size_t>(pick(static_cast<int>(shell.Floats().size())))];
            shell.DropPanels(frame->Ids(), FindDropTarget(shell, VacantSlots(shell), anywhere));
        }
        break;
    case 5:
        open.window.resize(700 + pick(900), 500 + pick(500));
        break;
    default: {
        const DropTarget target = FindDropTarget(shell, VacantSlots(shell), anywhere);
        shell.DropPanels({id}, target);
    }
    }
    Settle();
}

void TestRandom(const QString& factory) {
    std::cout << "[1] " << kSteps << " mudanças ao acaso em " << factory.toStdString() << std::endl;
    Open open(factory);
    std::mt19937 random(kSeed);
    for (int step = 0; step < kSteps && g_failures == 0; ++step) {
        RandomStep(open, random);
        CheckWhole(*open.shell, QString("no passo %1").arg(step));
    }
    open.shell->SetSpec(*FindFactory(factory));
    Settle();
    CheckWhole(*open.shell, "ao recomeçar da de fábrica");
}

void Send(QWidget& target, QEvent::Type type, const QPoint& global, Qt::MouseButton button, Qt::MouseButtons held) {
    QMouseEvent event(type, target.mapFromGlobal(global), global, button, held, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

QWidget* NameOf(const Open& open, const QString& id) {
    for (QToolButton* name : open.shell->findChildren<QToolButton*>("panelName_" + id)) {
        if (name->isVisible()) {
            return name;
        }
    }
    return nullptr;
}

bool OverlayUp(const Open& open) {
    const auto* overlay = open.shell->findChild<QWidget*>("dropOverlay");
    return overlay && overlay->isVisible();
}

void TestBrokenDrag() {
    std::cout << "[2] Arrasto interrompido: botão direito no meio e outro programa na frente" << std::endl;
    Open open("classico");
    QWidget* name = NameOf(open, "camadas");
    const QPoint from = name->mapToGlobal(name->rect().center());
    const QPoint to = open.shell->mapToGlobal(open.shell->CenterRect().center());
    Send(*name, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    Send(*name, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    Check(OverlayUp(open), "o arrasto começou");
    Send(*name, QEvent::MouseButtonPress, to, Qt::RightButton, Qt::LeftButton | Qt::RightButton);
    Send(*name, QEvent::MouseButtonRelease, to, Qt::RightButton, Qt::LeftButton);
    Check(OverlayUp(open), "o botão direito não interrompe");
    Send(*name, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    Settle();
    Check(!OverlayUp(open) && open.shell->Spec().IndexOfFloatingWith("camadas") >= 0, "e o esquerdo solta normalmente");

    name = NameOf(open, "cor");
    const QPoint color = name->mapToGlobal(name->rect().center());
    Send(*name, QEvent::MouseButtonPress, color, Qt::LeftButton, Qt::LeftButton);
    Send(*name, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    QEvent away(QEvent::ApplicationDeactivate);
    QApplication::sendEvent(qApp, &away);
    Check(!OverlayUp(open), "outro programa na frente desfaz o arrasto");
    Settle();
    Check(open.shell->Spec().IndexOfFloatingWith("cor") < 0, "e nada muda de lugar");
}

void TestTuckedAway() {
    std::cout << "[3] Recolhido pelo Tab: painel solto ali aparece; nas bordas, o Tab mostra tudo" << std::endl;
    Open open("classico");
    LiveShell& shell = *open.shell;
    shell.FloatPanels({"hist"}, QRect(400, 200, 300, 300), false);
    shell.ToggleImmersive();
    Check(!shell.Floats().front()->isVisible(), "o Tab recolhe a janelinha");
    shell.FloatPanels({"camadas"}, QRect(500, 300, 300, 300), false);
    Settle();
    Check(open.window.GetLayerPanelWidget()->isVisible(), "o painel que se solta recolhido não some");
    shell.SetSpec(*FindFactory("imersivo"));
    shell.FloatPanels({"camadas"}, QRect(500, 300, 300, 300), false);
    shell.ToggleImmersive();
    Check(shell.Floats().front()->isVisible(), "no Imersivo, mostrar tudo mostra também a janelinha");
}

void TestOrderAndPlace() {
    std::cout << "[4] A janelinha tocada vem para a frente; janela menor não muda o lugar guardado" << std::endl;
    Open open("classico");
    LiveShell& shell = *open.shell;
    const QRect place(900, 500, 300, 300);
    shell.FloatPanels({"camadas"}, place, false);
    shell.FloatPanels({"hist"}, place.translated(-40, -40), false);
    QWidget* name = NameOf(open, "camadas");
    const QPoint at = name->mapToGlobal(name->rect().center());
    Send(*name, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton);
    Send(*name, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton);
    Check(shell.Floats().back()->Ids() == QStringList("camadas"), "a tocada fica por cima");
    const DropTarget target = FindDropTarget(shell, VacantSlots(shell), place.center());
    Check(target.neighbour == "camadas", "e é ela que recebe o que se solta ali");
    open.window.resize(800, 500);
    DrawTest::PumpEventsFor(kSettledMs);
    Check(shell.rect().intersects(shell.Floats().back()->geometry()), "na janela menor ela continua ao alcance");
    Check(shell.Spec().floating.back().rect == place, "sem perder o lugar escolhido");
}

void TestReopened() {
    std::cout << "[5] Reabrir: a janela separada volta; numa janela pequena o lugar guardado fica" << std::endl;
    const QRect place(1000, 600, 300, 280);
    QString name;
    {
        Open open("classico");
        open.shell->FloatPanels({"camadas"}, QRect(100, 100, 320, 400), true);
        open.shell->FloatPanels({"hist"}, place, false);
        name = open.shell->Spec().name;
    }
    Open open(RequestedInterface(), QSize(800, 500));
    Check(open.shell && open.shell->Spec().name == name, "abre a cópia");
    Check(DrawTest::WaitFor([&]() { return open.window.GetLayerPanelWidget()->isVisible(); }, kWaitMs),
          "a janela separada aparece junto com o DRAW");
    DrawTest::PumpEventsFor(kSettledMs);
    Check(open.shell->Spec().floating.back().rect == place, "o lugar guardado não encolhe com a janela");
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
    for (const char* factory : {"classico", "estudio", "essencial", "imersivo"}) {
        TestRandom(QLatin1String(factory));
    }
    TestBrokenDrag();
    TestTuckedAway();
    TestOrderAndPlace();
    TestReopened();
    if (g_failures > 0) {
        std::cerr << "InterfaceStressUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "InterfaceStressUi: todos os testes passaram." << std::endl;
    return 0;
}
