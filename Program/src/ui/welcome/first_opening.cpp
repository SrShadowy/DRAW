#include "first_opening.hpp"

#include "../../core/base/logger.hpp"
#include "../common/app_language.hpp"
#include "../common/ui_text.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_colors.hpp"
#include "../interface/interface_startup.hpp"
#include "../main_window/startmain.h"
#include "../theme/theme.hpp"
#include "../theme/theme_storage.hpp"
#include "../workspace/user_settings_store.hpp"
#include "../workspace/workspace_profile_store.hpp"
#include "welcome_dialog.hpp"
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimer>

namespace Draw::Welcome {

namespace {

// Rodar sem tela é teste ou automação: não há quem responda.
bool SomeoneIsWatching() {
    const QString platform = QGuiApplication::platformName();
    return platform != QLatin1String("offscreen") && platform != QLatin1String("minimal");
}

ThemeSpec LikeTheSystem() {
    const bool light = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light;
    return light ? ThemePresets::DrawLight() : ThemePresets::DrawDark();
}

void SaveLanguage(UserSettingsStore& store, UiLanguage language) {
    UserSettings settings = store.Settings();
    settings.language = language;
    store.SetSettings(settings);
}

QString SaveThemeAndInterface(WelcomeDialog& dialog, const QString& interface) {
    QString theme_error;
    QString interface_error;
    const bool picked = dialog.PickedTheme();
    if (!dialog.SaveTheme(&theme_error)) {
        LOG_WARN("Boas-vindas", "Tema não gravado: {}", theme_error.toStdString());
    } else if (picked) {
        Zones::ChooseOwnTheme(Theme::Active());   // escolheu um tema: ele passa na frente das cores da interface
    }
    if (!Zones::RememberInterface(interface, &interface_error)) {
        LOG_WARN("Boas-vindas", "Interface não gravada: {}", interface_error.toStdString());
    }
    return QStringList{theme_error, interface_error}.join(QLatin1Char('\n')).trimmed();
}

QString NeedsReopening(bool language, bool panels) {
    if (language) {
        return UiText::tr("O idioma muda quando você abrir o DRAW de novo.");
    }
    return panels ? UiText::tr("Os painéis voltam quando você abrir o DRAW de novo, do jeito que estavam.") : QString();
}

} // namespace

bool IsFirstOpening(const QString& data_folder) {
    const QDir folder(data_folder);
    return !folder.exists(QLatin1String(kUserSettingsFileName)) && !folder.exists(QLatin1String(kWorkspaceStoreFileName));
}

void RunOnFirstOpening() {
    if (!SomeoneIsWatching() || !IsFirstOpening(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))) {
        return;
    }
    // É a única janela aberta: fechá-la não pode encerrar o programa.
    const bool quits = QGuiApplication::quitOnLastWindowClosed();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    {
        WelcomeDialog dialog({UiLanguage::Unset, Zones::ChosenInterface()});
        if (SameTheme(Theme::Active(), ThemePresets::SoftGraphite())) {   // quem já tem um tema seu fica com ele
            dialog.PreviewTheme(LikeTheSystem());
        }
        dialog.exec();
        const WelcomeChoices choices = dialog.Choices();
        UserSettingsStore store;
        store.Initialize();
        SaveLanguage(store, choices.language);
        (void)SaveThemeAndInterface(dialog, choices.interface);
    }
    QGuiApplication::setQuitOnLastWindowClosed(quits);
}

void ShowAgain(StartMain& window) {
    const UiLanguage language = ResolveUiLanguage(window.SettingsStore().Settings().language);
    const QString interface = Zones::ChosenInterface();
    WelcomeDialog dialog({language, interface}, &window);
    const bool accepted = dialog.exec() == QDialog::Accepted;
    InstallUiLanguage(language);   // a janela aberta continua no idioma em que nasceu
    if (!accepted) {
        return;
    }
    const WelcomeChoices choices = dialog.Choices();
    SaveLanguage(window.SettingsStore(), choices.language);
    const QString problem = SaveThemeAndInterface(dialog, choices.interface);
    if (!problem.isEmpty()) {
        QMessageBox::warning(&window, UiText::tr("Nem tudo foi salvo"), problem);
    }
    const bool panels_later = choices.interface.isEmpty() && Zones::InstalledShell(window) != nullptr;
    const QString later = NeedsReopening(choices.language != language, panels_later);
    if (!later.isEmpty()) {
        QMessageBox::information(&window, UiText::tr("Boas-vindas"), later);
    }
    if (choices.interface != interface) {
        // Na volta do laço de eventos: o menu que abriu esta tela muda de lugar com a troca.
        QTimer::singleShot(0, &window, [&window, choices]() { Zones::InstallInterface(window, choices.interface); });
    }
}

} // namespace Draw::Welcome
