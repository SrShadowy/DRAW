// F67 — as cores da interface no DRAW: desligado, manda o tema da pessoa; ligado, a janela veste as da
// interface; e o arquivo do tema dela (draw.theme) nunca recebe as cores da interface.
#include "../src/ui/common/app_appearance.hpp"
#include "../src/ui/interface/interface_choice.hpp"
#include "../src/ui/interface/interface_colors.hpp"
#include "../src/ui/interface/interface_file.hpp"
#include "../src/ui/interface/interface_startup.hpp"
#include "../src/ui/interface/live_shell.hpp"
#include "../src/ui/interface/theme_shades.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/interface_preferences_page.hpp"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/preferences/theme_editor_page.hpp"
#include "../src/ui/theme/theme.hpp"
#include "../src/ui/theme/theme_storage.hpp"
#include <QApplication>
#include <QDir>
#include <QListWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <iostream>

using namespace Draw;
using namespace Draw::Zones;

namespace {

constexpr int kDialogDelayMs = 30;
constexpr char kGreen[] = "#15803D";
int failures = 0;

void Check(bool ok, const QString& what) {
    std::cout << (ok ? "  ok: " : "  FALHOU: ") << what.toStdString() << std::endl;
    failures += ok ? 0 : 1;
}

void Shot(QWidget& widget, const QString& name) {
    const QString folder = qEnvironmentVariable("DRAW_TEST_SHOTS");
    if (!folder.isEmpty()) {
        QApplication::processEvents();
        widget.grab().save(QDir(folder).filePath("cores_" + name + ".png"));
    }
}

ThemeSpec OnDisk() {
    ThemeSpec theme;
    Check(ThemeStorage::LoadFromFile(ThemeStorage::DefaultFilePath(), theme).ok, "o draw.theme dá para ler");
    return theme;
}

bool Wears(const ThemeSpec& theme) {
    return SameTheme(Theme::Active(), theme);
}

struct Pages {
    QDialog& dialog;
    InterfacePreferencesPage& interfaces;
    ThemeEditorPage& theme;

    void Choose(const QString& name) const {
        interfaces.List()->setCurrentItem(interfaces.List()->findItems(name, Qt::MatchExactly).value(0));
        QApplication::processEvents();
    }
    void UseColors(bool on) const {
        interfaces.SetUsesColors(on);
        QApplication::processEvents();
    }
};

void Preferences(StartMain& window, bool confirm, const std::function<void(const Pages&)>& steps) {
    QTimer::singleShot(kDialogDelayMs, &window, [&]() {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        dialog->findChild<QTabWidget*>("tabs")->setCurrentWidget(dialog->findChild<QWidget*>("zonesTab"));
        steps({*dialog, *dialog->findChild<InterfacePreferencesPage*>(), *dialog->findChild<ThemeEditorPage*>()});
        confirm ? dialog->accept() : dialog->reject();
    });
    PreferencesDialog::Show(window);
    QApplication::processEvents();
}

InterfaceSpec SaveMine() {
    InterfaceSpec mine = *FindFactory("estudio");
    mine.factory_key.clear();
    mine.name = "Verde";
    mine.theme.preset = "claro";
    mine.theme.accent = kGreen;
    Check(SaveInterface(PathFor(mine.name), mine), "grava uma interface clara com destaque verde");
    return mine;
}

void TestOffByDefault(StartMain& window, const ThemeSpec& own) {
    std::cout << "[1] De fábrica, desligado" << std::endl;
    Check(!UsesInterfaceColors(), "a opção nasce desligada");
    InstallInterface(window, "estudio");
    Check(RememberInterface("estudio"), "como quem a escolheu");
    Check(Wears(own), "trocar de interface não mexe no tema");
}

void TestPreferences(StartMain& window, const ThemeSpec& own, const InterfaceSpec& mine) {
    std::cout << "[2] Preferências: prévia, Cancelar e OK" << std::endl;
    const ThemeSpec green = BuildTheme(mine.theme);
    Preferences(window, false, [&](const Pages& pages) {
        pages.UseColors(true);
        Check(Wears(BuildTheme(FindFactory("estudio")->theme)), "ligar já mostra as cores da escolhida");
        pages.Choose("Verde");
        Check(Wears(green), "trocar a escolhida troca a prévia");
        Shot(pages.dialog, "preferencias");
    });
    Check(Wears(own) && !UsesInterfaceColors(), "Cancelar devolve o tema e a opção");
    Preferences(window, true, [&](const Pages& pages) {
        pages.UseColors(true);
        pages.Choose("Verde");
    });
    Check(Wears(green) && UsesInterfaceColors() && InstalledShell(window)->Spec().name == "Verde", "OK: montagem e cores juntas");
    Check(SameTheme(OnDisk(), own) && SameTheme(OwnTheme(), own), "o tema da pessoa continua guardado como era");
    Shot(window, "verde");
    Preferences(window, true, [](const Pages&) {});
    Check(Wears(green) && SameTheme(OnDisk(), own), "abrir as Preferências e dar OK não grava as cores da interface no tema");
}

// O Criador grava e avisa com as Preferências ainda abertas.
void TestCreatorMeanwhile(StartMain& window, const ThemeSpec& own, InterfaceSpec mine) {
    std::cout << "[3] O Criador muda com as Preferências abertas" << std::endl;
    Check(RememberInterfaceColors(false), "desliga");
    ApplyColorsOf(InstalledRequest(window));
    Check(Wears(own), "desligar devolve o tema");
    for (const bool confirm : {true, false}) {
        Check(RememberInterfaceColors(false), "desligada ao abrir as Preferências");
        ApplyColorsOf(InstalledRequest(window));
        Preferences(window, confirm, [&](const Pages&) {
            Check(RememberInterfaceColors(true), "ligada no Criador");
            mine.theme.accent = confirm ? "#BE185D" : "#7C3AED";
            Check(SaveInterface(PathFor(mine.name), mine), "com outro destaque");
            InstallInterface(window, PathFor(mine.name));
        });
        Check(UsesInterfaceColors() && Wears(BuildTheme(mine.theme)),
              QString(confirm ? "OK" : "Cancelar") + " nas Preferências não desfaz o que o Criador fez");
        Check(SameTheme(OnDisk(), own) && SameTheme(OwnTheme(), own), "e o tema da pessoa segue intacto");
    }
}

void TestThemePageWins(StartMain& window) {
    std::cout << "[4] Mexer na aba Tema volta para o tema da pessoa" << std::endl;
    Preferences(window, true, [&](const Pages& pages) {
        pages.theme.SetSpec(ThemePresets::DrawDark());
        QApplication::processEvents();
        Check(!pages.interfaces.UsesColors(), "a opção se desliga sozinha");
    });
    Check(Wears(ThemePresets::DrawDark()) && !UsesInterfaceColors(), "vale o tema escolhido");
    Check(SameTheme(OnDisk(), ThemePresets::DrawDark()), "e é ele que fica gravado");
}

void TestPanelsAndRestart(const InterfaceSpec& mine) {
    std::cout << "[5] Painéis de sempre e a próxima abertura" << std::endl;
    Check(RememberInterfaceColors(true) && RememberInterface(PathFor(mine.name)), "liga e escolhe");
    ApplyColorsOf(RequestedInterface());
    Check(Theme::Active().colors.surface.window == ThemePresets::DrawLight().colors.surface.window, "a abertura já começa nas cores da interface");
    Check(RememberInterface(QString()) && UsesInterfaceColors(), "voltar aos painéis não esquece a opção");
    ApplyColorsOf(RequestedInterface());
    Check(Wears(ThemePresets::DrawDark()), "nos painéis vale o tema da pessoa");
    ApplyColorsOf("estudio");
    ChooseOwnTheme(ThemePresets::DrawLight());
    Check(Wears(ThemePresets::DrawLight()) && !UsesInterfaceColors(), "escolher um tema nas boas-vindas passa na frente");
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
    Check(ThemeStorage::LoadOrCreateActive().ok, "o tema da pessoa existe no disco");
    const ThemeSpec own = Theme::Active();
    const InterfaceSpec mine = SaveMine();
    StartMain window;
    window.resize(1366, 768);
    window.show();
    TestOffByDefault(window, own);
    TestPreferences(window, own, mine);
    TestCreatorMeanwhile(window, own, mine);
    TestThemePageWins(window);
    TestPanelsAndRestart(mine);
    std::cout << (failures ? "falhas: " + std::to_string(failures) : std::string("todos os testes passaram")) << std::endl;
    return failures ? 1 : 0;
}
