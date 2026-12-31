// O OK das Preferências: gravar os ajustes, o tema e a interface, e as cores que valem na tela.
#include "preferences_dialog.hpp"
#include "ui_preferences_dialog.h"
#include "pressure_preferences_page.hpp"

#include "../interface/interface_choice.hpp"
#include "../interface/interface_colors.hpp"
#include "../interface/interface_startup.hpp"
#include "../interface/theme_shades.hpp"
#include "../main_window/startmain.h"
#include "../theme/theme_storage.hpp"
#include "../workspace/workspace_profiles_ui.hpp"
#include <QLabel>
#include <QMessageBox>
#include <QTimer>

namespace Draw {

void PreferencesDialog::CommitChanges() {
    settings_.autosave_enabled = ui->autosaveEnabled->isChecked();
    settings_.autosave_interval_seconds =
        static_cast<uint32_t>(ui->autosaveInterval->value());
    settings_.history_max_megabytes = static_cast<uint32_t>(ui->historyMb->value());
    settings_.history_max_steps = static_cast<uint32_t>(ui->historySteps->value());
    settings_.floating_always_on_top = ui->alwaysOnTop->isChecked();
    settings_.updates.check_on_startup = ui->checkUpdatesOnStartup->isChecked();
    if (ui->startupNothing->isChecked()) {
        settings_.startup.open = StartupOpenMode::Nothing;
    } else if (ui->startupNewCanvas->isChecked()) {
        settings_.startup.open = StartupOpenMode::NewCanvasDialog;
    } else if (ui->startupLastWork->isChecked()) {
        settings_.startup.open = StartupOpenMode::LastWork;
    } else {
        settings_.startup.open = StartupOpenMode::DefaultCanvas;
    }
    settings_.language = static_cast<UiLanguage>(ui->language->currentData().toInt());
    // F25/F40c: o vermelho da máscara e a prévia do pincel são de outros menus, não desta página.
    const DisplaySettings before = settings_.display;
    settings_.display = gpu_page_->EditedDisplay();
    settings_.display.mask_tint = before.mask_tint;
    settings_.display.brush_preview = before.brush_preview;
    settings_.gpu_device = gpu_page_->EditedDevice();
    settings_.auto_shape.enabled = ui->autoShapeEnabled->isChecked();
    settings_.auto_shape.hold_ms = ui->autoShapeHold->value();
    settings_.shortcut_overrides = shortcuts_page_->Edited().ToOverrides();
    settings_.input = input_page_->Edited();
    settings_.input.pressure_curve = pressure_page_->Edited();   // F49: página própria
    window_.SettingsStore().SetSettings(settings_);

    CommitTheme();
    WorkspaceProfilesUi::ApplyFloatingAlwaysOnTop(window_);
    CommitInterface();
}

bool PreferencesDialog::ColorsComeFromInterface() const {
    return interface_page_->UsesColors() && !interface_page_->Selected().isEmpty();
}

void PreferencesDialog::PreviewColors() {
    const bool from_interface = ColorsComeFromInterface();
    interface_colors_note_->setVisible(from_interface);
    const auto spec = from_interface ? Zones::FindInterface(interface_page_->Selected()) : std::nullopt;
    theme_session_->Preview(spec ? Zones::BuildTheme(spec->theme) : theme_page_->Current());
}

// O draw.theme é só o tema da pessoa: as cores da interface nunca vão para ele.
void PreferencesDialog::CommitTheme() {
    PreviewColors();   // o OK pode chegar antes da prévia da última mudança
    const ThemeSpec own = theme_page_->Current();
    QString error;
    if (!SameTheme(own, Zones::OwnTheme()) && !ThemeStorage::SaveToFile(ThemeStorage::DefaultFilePath(), own, &error)) {
        QMessageBox::warning(&window_, tr("Tema não salvo"), error + tr("\nO tema anterior foi restaurado."));
        return;
    }
    if (interface_page_->ColorsOptionChanged() && !Zones::RememberInterfaceColors(interface_page_->UsesColors(), &error)) {
        QMessageBox::warning(&window_, tr("Interface não salva"), error);
    }
    Zones::KeepOwnTheme(own);
    // Sem mudança aqui, vale o que está gravado: o Criador pode ter trocado com esta janela aberta.
    Zones::ApplyColorsOf(interface_page_->Changed() ? interface_page_->Selected() : Zones::RequestedInterface());
    theme_session_->Keep();   // por último: o que está na tela agora é o que fica ao fechar
}

void PreferencesDialog::CommitInterface() {
    if (!interface_page_->Changed()) {
        return;
    }
    const QString request = interface_page_->Selected();
    QString error;
    if (!Zones::RememberInterface(request, &error)) {
        QMessageBox::warning(&window_, tr("Interface não salva"), error);
    }
    // Na volta do laço de eventos: o diálogo pode ter sido aberto por um menu que a troca muda de lugar.
    QTimer::singleShot(0, &window_, [&window = window_, request]() { Zones::InstallInterface(window, request); });
}

bool PreferencesDialog::Show(StartMain& window, Opening opening) {
    bool accepted = false;
    {
        PreferencesDialog dlg(window, &window);   // filho da janela: abre centrado e na frente dela
        if (opening == Opening::Layouts) {
            dlg.ui->tabs->setCurrentWidget(Zones::InstalledShell(window) ? dlg.ui->zonesTab : dlg.ui->layoutsTab);
        }
        accepted = dlg.exec() == QDialog::Accepted;
        if (accepted) {
            dlg.CommitChanges();
        }
    }
    if (!accepted) {
        // A prévia voltou às cores da abertura; o Criador pode ter mudado as da interface nesse meio-tempo.
        Zones::ApplyColorsOf(Zones::InstalledRequest(window));
    }
    return accepted;
}

} // namespace Draw
