// A barra de menus e as Preferências, que precisam caber em tela pequena. Os menus: a ordem, nenhum menu com um item só e nenhuma letra de acesso (Alt+letra)
// repetida no mesmo menu, em português e em inglês.
//
// DRAW_TEST_SHOTS=<pasta> grava uma imagem de cada menu e de cada aba.

#undef NDEBUG
#include <cassert>

#include "../src/ui/common/app_language.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/preferences/preferences_dialog.hpp"
#include "../src/ui/theme/theme.hpp"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QMenuBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <iostream>
#include <set>
#include <vector>

using namespace Draw;

namespace {

constexpr int kMinMenuItems = 2;
// Num notebook de 768 px de altura sobram uns 680 para a janela.
constexpr int kMaxMenuHeight = 300;
constexpr int kMaxRoomyMenuHeight = 380;   // nos temas DRAW as linhas têm mais respiro
constexpr int kMaxPreferencesHeight = 500;
constexpr int kPreferencesTabs = 8;

QChar AccessLetter(const QString& text) {
    const QString plain = QString(text).remove(QStringLiteral("&&"));
    const qsizetype mark = plain.indexOf('&');
    return mark >= 0 && mark + 1 < plain.size() ? plain[mark + 1].toLower() : QChar();
}

bool LettersAreUnique(const QList<QAction*>& actions, const QString& where) {
    std::set<QChar> used;
    bool unique = true;
    for (const QAction* action : actions) {
        const QChar letter = AccessLetter(action->text());
        if (!action->isVisible() || action->isSeparator() || letter.isNull()) {
            continue;
        }
        if (!used.insert(letter).second) {
            std::cerr << "letra repetida em " << where.toStdString() << ": " << action->text().toStdString() << "\n";
            unique = false;
        }
    }
    return unique;
}

// Nos temas DRAW os comandos principais têm ícone; no Soft Graphite, trocado com a janela aberta, nenhum.
void TestRoomyMenus() {
    const bool installed = InstallUiLanguage(UiLanguage::PortugueseBrazil);
    assert(installed);
    StartMain window;
    window.show();
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    std::vector<QSize> as_always;   // aberta no Soft Graphite, antes de qualquer troca
    for (const QAction* top : window.menuBar()->actions()) {
        as_always.push_back(top->menu()->sizeHint());
    }
    const auto check = [&](const ThemeSpec& theme, const char* name, bool roomy) {
        Theme::SetActive(theme);
        Theme::ApplyToOpenApplication();
        const QList<QAction*> bar = window.menuBar()->actions();
        for (const QAction* top : bar) {
            QMenu* menu = top->menu();
            assert(menu->sizeHint().height() <= (roomy ? kMaxRoomyMenuHeight : kMaxMenuHeight));
            assert(roomy || menu->sizeHint() == as_always[static_cast<size_t>(bar.indexOf(top))]);
            menu->resize(menu->sizeHint());
            for (const QAction* action : menu->actions()) {
                assert(action->isCheckable() ? action->icon().isNull() : true);
                assert(action->icon().isNull() || roomy);
            }
            menu->setActiveAction(menu->actions().front());   // a linha escolhida sai na imagem
            if (!shots.isEmpty()) {
                menu->grab().save(QString("%1/menu_%2_%3.png").arg(shots, name).arg(bar.indexOf(top)));
            }
            menu->hide();
        }
        assert(window.findChild<QAction*>("actionSalvar")->icon().isNull() != roomy);
        // O canto é transparente só com cantos redondos.
        QMenu& file = *bar.front()->menu();
        QImage picture(file.sizeHint(), QImage::Format_ARGB32);
        picture.fill(Qt::transparent);
        file.resize(picture.size());
        file.render(&picture, QPoint(), QRegion(), QWidget::DrawChildren);
        assert(!roomy || qAlpha(picture.pixel(0, 0)) == 0);
        assert(file.testAttribute(Qt::WA_TranslucentBackground) == roomy);
    };
    check(ThemePresets::DrawDark(), "escuro", true);
    check(ThemePresets::DrawLight(), "claro", true);
    check(ThemePresets::SoftGraphite(), "graphite", false);
}

void CheckMenus(UiLanguage language, const char* suffix) {
    const bool installed = InstallUiLanguage(language);
    assert(installed);
    StartMain window;
    window.show();
    const QList<QAction*> bar = window.menuBar()->actions();
    bool unique = LettersAreUnique(bar, "a barra");
    for (QAction* top : bar) {
        QMenu* menu = top->menu();
        assert(menu);
        int items = 0;
        for (const QAction* action : menu->actions()) {
            items += action->isVisible() && !action->isSeparator() ? 1 : 0;
        }
        assert(items >= kMinMenuItems);
        assert(menu->sizeHint().height() <= kMaxMenuHeight);
        unique = LettersAreUnique(menu->actions(), menu->title()) && unique;
        const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
        if (!shots.isEmpty()) {
            menu->grab().save(QString("%1/menu_%2_%3.png").arg(shots, suffix).arg(bar.indexOf(top)));
        }
    }
    assert(unique);

    PreferencesDialog preferences(window, &window);
    preferences.show();
    QApplication::processEvents();
    assert(preferences.height() <= kMaxPreferencesHeight);
    auto* tabs = preferences.findChild<QTabWidget*>("tabs");
    assert(tabs && tabs->count() == kPreferencesTabs);
    const QString shots = qEnvironmentVariable("DRAW_TEST_SHOTS");
    for (int i = 0; i < tabs->count() && !shots.isEmpty(); ++i) {
        tabs->setCurrentIndex(i);
        QApplication::processEvents();
        preferences.grab().save(QString("%1/pref_%2_%3.png").arg(shots, suffix).arg(i));
    }
}

void TestOrder() {
    std::cout << "[1] ordem: o desenho primeiro, a vista depois, ajuda por último\n";
    const bool installed = InstallUiLanguage(UiLanguage::PortugueseBrazil);
    assert(installed);
    const StartMain window;
    QStringList titles;
    for (const QAction* top : window.menuBar()->actions()) {
        titles << QString(top->text()).remove('&');
    }
    assert(titles == QStringList({"Arquivo", "Editar", "Seleção", "Camadas", "Imagem", "Filtros", "Visualização",
                                  "Conexão", "Ajuda"}));
}

} // namespace

int main(int argc, char** argv) {
    QTemporaryDir home;
    for (const char* name : {"HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "LOCALAPPDATA"}) {
        qputenv(name, home.path().toUtf8());
    }
    QApplication app(argc, argv);
    TestOrder();
    std::cout << "[2] sem menu de um item só nem letra repetida, nas duas línguas\n";
    CheckMenus(UiLanguage::PortugueseBrazil, "pt");
    CheckMenus(UiLanguage::English, "en");
    std::cout << "[3] ícones, respiro e cantos redondos nos temas DRAW; o Soft Graphite como sempre\n";
    TestRoomyMenus();
    std::cout << "OK\n";
    return 0;
}
