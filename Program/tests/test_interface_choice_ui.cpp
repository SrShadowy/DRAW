// A escolha da interface (Preferências → Interface) na janela real: a página mostra os painéis, as
// quatro de fábrica e as do usuário; o OK grava e monta com a janela aberta, e o traço continua
// chegando ao desenho; Cancelar não muda nada; voltar aos painéis vale na abertura seguinte, com o
// arranjo de antes; escolha apagada ou estragada abre como sempre.
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/interface_preferences_page.hpp"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "canvas_pixel_hash.hpp"
#include "event_wait.hpp"
#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QKeyEvent>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr int kWaitMs = 5000;
constexpr int kSaveDelayMs = 400;   // passa do atraso da gravação do layout
constexpr int kDialogDelayMs = 30;
constexpr int kLayerDockWidth = 340;
constexpr int kStrokeMoves = 6;
constexpr QSize kWindow(1366, 768);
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
        widget.grab().save(QDir(folder).filePath(QStringLiteral("escolha_%1.png").arg(name)));
    }
}

// Abre as Preferências, escolhe pelo nome e fecha.
void Pick(StartMain& window, const QString& name, bool confirm) {
    bool found = false;
    QTimer::singleShot(kDialogDelayMs, &window, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto* page = dialog ? dialog->findChild<InterfacePreferencesPage*>() : nullptr;
        if (page) {
            auto* tabs = dialog->findChild<QTabWidget*>("tabs");
            tabs->setCurrentWidget(dialog->findChild<QWidget*>("zonesTab"));
            const QList<QListWidgetItem*> items = page->List()->findItems(name, Qt::MatchExactly);
            found = items.size() == 1;
            if (found) {
                page->List()->setCurrentItem(items.front());
                QApplication::processEvents();
                Shot(*dialog, name.section(' ', 0, 0));
            }
        }
        if (dialog) {
            confirm ? dialog->accept() : dialog->reject();
        }
    });
    PreferencesDialog::Show(window);
    QApplication::processEvents();
    Check(found, "a página mostra " + name);
}

void Mouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, target.mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

void CheckDraws(StartMain& window, const QString& where) {
    const auto before = TestHash::HashCanvasPixels(*window.ActiveCanvas());
    CanvasWidget& canvas = *window.GetCanvasWidget();
    const QPointF start(canvas.width() * 0.4, canvas.height() * 0.4);
    Mouse(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton);
    for (int i = 1; i <= kStrokeMoves; ++i) {
        Mouse(canvas, QEvent::MouseMove, start + QPointF(12.0 * i, 5.0 * i), Qt::LeftButton);
    }
    Mouse(canvas, QEvent::MouseButtonRelease, start + QPointF(12.0 * kStrokeMoves, 5.0 * kStrokeMoves), Qt::NoButton);
    Check(DrawTest::WaitFor([&]() { return TestHash::HashCanvasPixels(*window.ActiveCanvas()) != before; }, kWaitMs),
          where + ": o traço chega ao desenho");
}

// Fecha de verdade (é aí que o arranjo é gravado), sem salvar o rabisco do teste.
void CloseDiscarding(StartMain& window) {
    QTimer::singleShot(kDialogDelayMs, &window, []() {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            const QList<QAbstractButton*> buttons = box->buttons();
            const auto discard = std::find_if(buttons.begin(), buttons.end(), [box](QAbstractButton* button) {
                return box->buttonRole(button) == QMessageBox::DestructiveRole;
            });
            if (discard != buttons.end()) {
                (*discard)->click();
            }
        }
    });
    Check(window.close(), "a janela fecha");
}

void TestChoiceFile() {
    std::cout << "[1] A escolha vai e volta; apagada ou estragada, abre como sempre" << std::endl;
    Check(InterfacesFolder().endsWith("/interface"), "as criações ficam na pasta interface");
    Check(ChosenInterface().isEmpty(), "sem escolha, painéis");
    Check(RememberInterface("estudio") && ChosenInterface() == "estudio", "de fábrica");

    InterfaceSpec mine = *FindFactory("essencial");
    mine.factory_key.clear();
    mine.name = QStringLiteral("Minha à toa");
    Check(SaveInterface(PathFor(mine.name), mine), "grava a do usuário");
    Check(LoadSaved().size() == 1 && LoadSaved().front().name == mine.name, "e lê com o mesmo nome");
    Check(RememberInterface(RequestFor(mine)) && ChosenInterface() == PathFor(mine.name), "do usuário");
    Check(RequestedInterface() == PathFor(mine.name), "é ela que abre");
    qputenv(kInterfaceEnvVar, kDockPanelsRequest);
    Check(RequestedInterface().isEmpty(), "DRAW_INTERFACE=paineis passa por cima da escolha");
    qunsetenv(kInterfaceEnvVar);

    QFile broken(QDir(InterfacesFolder()).filePath("em_uso.json"));
    Check(broken.open(QIODevice::WriteOnly) && broken.write("{ quebrado") > 0, "estraga o arquivo");
    broken.close();
    Check(ChosenInterface().isEmpty(), "arquivo estragado = painéis");
    Check(RememberInterface(QString()) && !broken.exists(), "voltar aos painéis apaga a escolha");
}

void TestNoWayOutIsRefused() {
    std::cout << "[2] Interface sem menu aparece, mas não dá para escolher" << std::endl;
    InterfaceSpec trap = *FindFactory("essencial");
    trap.factory_key.clear();
    trap.name = QStringLiteral("Sem saida");
    trap.Remove("menu");
    Check(!HasMenu(trap) && HasMenu(*FindFactory("imersivo")), "sabe quem tem menu");
    Check(SaveInterface(PathFor(trap.name), trap), "grava a sem menu");
    InterfacePreferencesPage page(QString(), false);
    const QList<QListWidgetItem*> items = page.List()->findItems(trap.name, Qt::MatchExactly);
    Check(items.size() == 1 && !items.front()->flags().testFlag(Qt::ItemIsEnabled), "fica desligada na lista");
    QFile::remove(PathFor(trap.name));
}

void TestSwitchWithWindowOpen() {
    std::cout << "[3] OK monta na hora e lembra; Cancelar não muda nada" << std::endl;
    int layer_width = 0;
    {
        StartMain window;
        window.resize(kWindow);
        window.show();
        window.findChild<QDockWidget*>("DockScratchpad")->hide();
        window.resizeDocks({window.findChild<QDockWidget*>("DockLayer")}, {kLayerDockWidth}, Qt::Horizontal);
        QApplication::processEvents();
        layer_width = window.findChild<QDockWidget*>("DockLayer")->width();
        Pick(window, QStringLiteral("Estúdio"), false);
        Check(!InstalledShell(window) && ChosenInterface().isEmpty(), "Cancelar não muda nada");
        for (const char* key : {"essencial", "estudio", "imersivo", "classico"}) {
            const QString name = FindFactory(key)->name;
            Pick(window, name, true);
            const LiveShell* shell = InstalledShell(window);
            Check(shell && shell->Spec().factory_key == key, name + ": montada com a janela aberta");
            Check(ChosenInterface() == key, name + ": lembrada");
            CheckDraws(window, name);
            Shot(window, key);
        }
        Pick(window, QStringLiteral("Painéis (atual)"), true);
        Check(ChosenInterface().isEmpty() && !InstalledShell(window), "painéis: voltam na hora");
        Check(!window.findChild<QDockWidget*>("DockScratchpad")->isVisible(), "o painel fechado volta fechado");
        Check(window.findChild<QDockWidget*>("DockLayer")->width() == layer_width, "e a largura é a de antes");
        CheckDraws(window, "de volta aos painéis");
        CloseDiscarding(window);
    }
    StartMain window;
    Check(!InstallInterface(window, RequestedInterface()), "abre com os painéis");
    window.show();
    DrawTest::PumpEventsFor(kSaveDelayMs);
    Check(!window.findChild<QDockWidget*>("DockScratchpad")->isVisible(), "o painel fechado continua fechado");
    const int now = window.findChild<QDockWidget*>("DockLayer")->width();
    Check(now == layer_width, QString("a largura de antes (%1) voltou (%2)").arg(layer_width).arg(now));
    window.close();
}

void TestOpensWithTheChosen() {
    std::cout << "[4] A abertura seguinte monta a escolhida; com o imersivo dos painéis ligado, também troca" << std::endl;
    Check(RememberInterface("essencial"), "grava a escolha");
    {
        StartMain window;
        const LiveShell* shell = InstallInterface(window, RequestedInterface());
        Check(shell && shell->Spec().factory_key == "essencial", "monta a escolhida");
        window.show();
        QApplication::processEvents();
        window.close();
    }
    Check(RememberInterface(QString()), "volta aos painéis");
    StartMain window;
    window.resize(kWindow);
    window.show();
    QApplication::processEvents();
    QKeyEvent tab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QApplication::sendEvent(window.GetCanvasWidget(), &tab);
    Check(window.IsImmersiveMode(), "o Tab liga o imersivo dos painéis");
    Pick(window, QStringLiteral("Essencial"), true);
    Check(InstalledShell(window) && !window.IsImmersiveMode(), "sai do imersivo antes de trocar");
    CheckDraws(window, "depois do imersivo");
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
    TestChoiceFile();
    TestNoWayOutIsRefused();
    TestSwitchWithWindowOpen();
    TestOpensWithTheChosen();
    if (g_failures > 0) {
        std::cerr << "InterfaceChoiceUi: " << g_failures << " falha(s)" << std::endl;
        return 1;
    }
    std::cout << "InterfaceChoiceUi: todos os testes passaram." << std::endl;
    return 0;
}
