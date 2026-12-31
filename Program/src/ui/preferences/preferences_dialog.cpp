#include "preferences_dialog.hpp"
#include "ui_preferences_dialog.h"

#include "../canvas/canvas_widget.hpp"
#include "../dialogs/update_checker.hpp"
#include "shortcuts_preferences_page.hpp"
#include "gpu_preferences_page.hpp"
#include "input_preferences_page.hpp"
#include "pressure_preferences_page.hpp"
#include "theme_editor_page.hpp"
#include "theme_preview_session.hpp"
#include "../creator/creator_link.hpp"
#include "../interface/interface_choice.hpp"
#include "../interface/interface_startup.hpp"
#include "../theme/theme_storage.hpp"
#include "../workspace/window_layout_builder.hpp"
#include "../workspace/workspace_profiles_ui.hpp"
#include "../theme/project/filter_modal_theme.hpp"
#include "../main_window/startmain.h"
#include "../common/app_language.hpp"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <utility>
#include <vector>

namespace Draw {

PreferencesDialog::PreferencesDialog(StartMain& window, QWidget* parent)
    : QDialog(parent), window_(window), ui(new Ui::PreferencesDialog),
      settings_(window.SettingsStore().Settings()) {
    ui->setupUi(this);
    ThemeProject::FilterModalTheme::Apply(this);

    SetupGeneral();
    SetupPages();
    SetupLayouts();
    SetupFooter();
}

PreferencesDialog::~PreferencesDialog() {
    delete ui;
}

void PreferencesDialog::SetupGeneral() {
    ui->autosaveInterval->setRange(static_cast<int>(kAutosaveMinSeconds),
                                   static_cast<int>(kAutosaveMaxSeconds));
    ui->autosaveInterval->setSuffix(QStringLiteral(" s"));
    ui->historyMb->setRange(static_cast<int>(kHistoryMinMegabytes),
                            static_cast<int>(kHistoryMaxMegabytes));
    ui->historyMb->setSuffix(QStringLiteral(" MB"));
    ui->historySteps->setRange(static_cast<int>(kHistoryMinSteps),
                               static_cast<int>(kHistoryMaxSteps));

    ui->autosaveEnabled->setChecked(settings_.autosave_enabled);
    ui->autosaveInterval->setValue(static_cast<int>(settings_.autosave_interval_seconds));
    ui->autosaveInterval->setEnabled(settings_.autosave_enabled);
    ui->historyMb->setValue(static_cast<int>(settings_.history_max_megabytes));
    ui->historySteps->setValue(static_cast<int>(settings_.history_max_steps));
    ui->checkUpdatesOnStartup->setChecked(settings_.updates.check_on_startup);
    connect(ui->checkUpdatesNow, &QPushButton::clicked, this, &PreferencesDialog::CheckUpdatesNow);
    connect(ui->autosaveEnabled, &QCheckBox::toggled,
            ui->autosaveInterval, &QSpinBox::setEnabled);

    // F26 — forma automática.
    ui->autoShapeHold->setRange(kMinAutoShapeHoldMs, kMaxAutoShapeHoldMs);
    ui->autoShapeHold->setSuffix(QStringLiteral(" ms"));
    // Cada língua no próprio nome: quem não lê a atual acha a sua.
    ui->language->addItem(QStringLiteral("Português (Brasil)"), static_cast<int>(UiLanguage::PortugueseBrazil));
    ui->language->addItem(QStringLiteral("English"), static_cast<int>(UiLanguage::English));
    ui->language->setCurrentIndex(ResolveUiLanguage(settings_.language) == UiLanguage::English ? 1 : 0);

    LoadAutoShape();
    connect(ui->autoShapeEnabled, &QCheckBox::toggled, ui->autoShapeHold, &QSpinBox::setEnabled);
    LoadStartup();
}

void PreferencesDialog::LoadStartup() {
    ui->startupNothing->setChecked(settings_.startup.open == StartupOpenMode::Nothing);
    ui->startupNewCanvas->setChecked(settings_.startup.open == StartupOpenMode::NewCanvasDialog);
    ui->startupDefaultCanvas->setChecked(settings_.startup.open == StartupOpenMode::DefaultCanvas);
    ui->startupLastWork->setChecked(settings_.startup.open == StartupOpenMode::LastWork);
}

void PreferencesDialog::CheckUpdatesNow() {
    if (!update_checker_) {
        update_checker_ = new UpdateChecker(this);
    }
    ui->checkUpdatesNow->setEnabled(false);
    ui->updateCheckStatus->setText(tr("Verificando..."));

    update_checker_->CheckNow(this, QString::fromLatin1(DRAW_APP_VERSION),
                              [this](UpdateChecker::CheckResult result, const QString& tag) {
        ui->checkUpdatesNow->setEnabled(true);
        switch (result) {
        case UpdateChecker::CheckResult::Newer:
            ui->updateCheckStatus->setText(
                tr("Nova versão disponível: %1.").arg(NormalizeVersion(tag)));
            break;
        case UpdateChecker::CheckResult::UpToDate:
            ui->updateCheckStatus->setText(
                tr("Você já está na última versão (%1).")
                    .arg(QString::fromLatin1(DRAW_APP_VERSION)));
            break;
        case UpdateChecker::CheckResult::Failed:
            ui->updateCheckStatus->setText(
                tr("Não foi possível verificar agora. Confira a conexão."));
            break;
        }
    });
}

void PreferencesDialog::LoadAutoShape() {
    ui->autoShapeEnabled->setChecked(settings_.auto_shape.enabled);
    ui->autoShapeHold->setValue(settings_.auto_shape.hold_ms);
    ui->autoShapeHold->setEnabled(settings_.auto_shape.enabled);
}

void PreferencesDialog::SetupPages() {
    interface_page_ = new InterfacePreferencesPage(Zones::ChosenInterface(),
                                                   Zones::InstalledShell(window_) != nullptr, ui->zonesTab);
    ui->zonesLayout->addWidget(interface_page_);
    connect(interface_page_, &InterfacePreferencesPage::creatorRequested, this,
            [this](const QString& request) { Creator::CreatorHost::Open(window_, request); });

    // F16 — prévia ao vivo; o tema só vai para o draw.theme no OK. Qualquer outra saída
    // (Cancelar/Esc) reverte no destrutor da sessão.
    theme_page_ = new ThemeEditorPage(Theme::Active(), ui->interfaceTab);
    ui->interfaceLayout->addWidget(theme_page_);
    theme_session_ = std::make_unique<ThemePreviewSession>([this]() {
        ThemeProject::FilterModalTheme::Apply(this);
    });
    connect(theme_page_, &ThemeEditorPage::specChanged, this,
            [this](const ThemeSpec& spec) { theme_session_->Preview(spec); });

    // F12 — edita uma cópia; só vale ao confirmar (OK).
    shortcuts_page_ = new ShortcutsPreferencesPage(window_.Shortcuts(), ui->shortcutsTab);
    ui->shortcutsLayout->addWidget(shortcuts_page_);
    connect(shortcuts_page_, &ShortcutsPreferencesPage::assignmentRefused, this,
            [this](const QString& message) {
                QMessageBox::warning(this, tr("Atalho não atribuído"), message);
            });

    // F49/F48 — a caneta inteira numa aba: a curva de pressão, os botões e as teclas modificadoras.
    pressure_page_ = new PressurePreferencesPage(settings_.input.pressure_curve, ui->penPage);
    ui->penLayout->addWidget(pressure_page_);
    input_page_ = new InputPreferencesPage(settings_.input, ui->penPage);
    ui->penLayout->addWidget(input_page_);
    connect(input_page_, &InputPreferencesPage::assignmentRefused, this,
            [this](const QString& message) {
                QMessageBox::warning(this, tr("Tecla não atribuída"), message);
            });

    // Desempenho: o desfazer (no formulário), o traço pesado e, da F64, a placa de vídeo.
    ui->performanceLayout->addWidget(input_page_->HeavyStrokeBox());
    gpu_page_ = new GpuPreferencesPage(settings_.display, settings_.gpu_device, ui->performancePage);
    ui->performanceLayout->addWidget(gpu_page_);
    for (QLayout* embedded : {interface_page_->layout(), pressure_page_->layout(), input_page_->layout(), gpu_page_->layout()}) {
        embedded->setContentsMargins(0, 0, 0, 0);   // a margem já é a da aba
    }
}

void PreferencesDialog::SetupLayouts() {
    const auto& profiles = window_.ProfileStore().Profiles();
    for (const auto& profile : profiles) {
        ui->profiles->addItem(QString::fromStdString(profile.name));
    }
    ui->profiles->setCurrentIndex(static_cast<int>(window_.ProfileStore().ActiveIndex()));

    struct VisibilityBox {
        ComponentVisibility flag;
        QCheckBox* check;
    };
    const VisibilityBox boxes[] = {
        {ComponentVisibility::Menu, ui->visMenu},
        {ComponentVisibility::QuickBar, ui->visQuickBar},
        {ComponentVisibility::StatusBar, ui->visStatusBar},
        {ComponentVisibility::TabBar, ui->visTabBar},
        {ComponentVisibility::DockTool, ui->visTool},
        {ComponentVisibility::DockScratchpad, ui->visScratchpad},
        {ComponentVisibility::DockColor, ui->visColor},
        {ComponentVisibility::DockLayer, ui->visLayer},
    };
    for (const auto& box : boxes) {
        visibility_boxes_.emplace_back(box.flag, box.check);
    }
    LoadVisibility(ui->profiles->currentIndex());

    for (const auto& [flag, check] : visibility_boxes_) {
        connect(check, &QCheckBox::toggled, this, [this, flag](bool on) {
            const WorkspaceProfile* active = window_.ProfileStore().ActiveProfile();
            if (!active) {
                return;
            }
            const uint32_t index = window_.ProfileStore().ActiveIndex();
            const uint16_t current = active->visible_components;
            const uint16_t mask = on ? static_cast<uint16_t>(current | ToMask(flag))
                                     : static_cast<uint16_t>(current & ~ToMask(flag));
            window_.ProfileStore().UpdateProfile(
                index, WindowLayoutBuilder::CaptureSnapshot(window_), mask);
            WindowLayoutBuilder::ApplyVisibility(window_, mask);
        });
    }

    connect(ui->btnSaveAs, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, tr("Salvar layout como"), tr("Nome do perfil:"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || name.trimmed().isEmpty()) {
            return;
        }
        const uint32_t index = window_.SaveCurrentAsProfile(name.trimmed().toStdString());
        if (index == WorkspaceProfileIO::kNoProfile) {
            QMessageBox::warning(this, tr("Perfil não criado"),
                                 tr("Nome vazio, já usado, ou limite de perfis atingido."));
            return;
        }
        ui->profiles->addItem(QString::fromStdString(
            window_.ProfileStore().Profiles()[index].name));
        ui->profiles->setCurrentIndex(static_cast<int>(index));
        WorkspaceProfilesUi::RefreshProfileSelector(window_);
    });

    connect(ui->btnRename, &QPushButton::clicked, this, [this]() {
        const int index = ui->profiles->currentIndex();
        if (index <= 0) {
            QMessageBox::information(this, tr("Renomear"),
                                     tr("O perfil Default não pode ser renomeado."));
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Renomear perfil"),
                                                   tr("Novo nome:"), QLineEdit::Normal,
                                                   ui->profiles->currentText(), &ok);
        if (!ok || name.trimmed().isEmpty()) {
            return;
        }
        if (!window_.ProfileStore().RenameProfile(static_cast<uint32_t>(index),
                                                  name.trimmed().toStdString())) {
            QMessageBox::warning(this, tr("Nome inválido"),
                                 tr("Nome vazio, reservado ou já usado."));
            return;
        }
        ui->profiles->setItemText(index, name.trimmed());
        WorkspaceProfilesUi::RefreshProfileSelector(window_);
    });

    connect(ui->btnDelete, &QPushButton::clicked, this, [this]() {
        const int index = ui->profiles->currentIndex();
        if (index <= 0) {
            QMessageBox::information(this, tr("Excluir"),
                                     tr("O perfil Default não pode ser excluído."));
            return;
        }
        if (!window_.ProfileStore().DeleteProfile(static_cast<uint32_t>(index))) {
            return;
        }
        ui->profiles->removeItem(index);
        ui->profiles->setCurrentIndex(static_cast<int>(window_.ProfileStore().ActiveIndex()));
        WorkspaceProfilesUi::RefreshProfileSelector(window_);
    });

    connect(ui->btnDefault, &QPushButton::clicked, this, [this]() {
        window_.ProfileStore().RestoreDefault(WindowLayoutBuilder::FactorySnapshot());
        window_.ApplyWorkspaceProfile(0);
        ui->profiles->setCurrentIndex(0);
        LoadVisibility(0);
        WorkspaceProfilesUi::RefreshProfileSelector(window_);
    });

    connect(ui->profiles, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                if (index >= 0) {
                    window_.ApplyWorkspaceProfile(static_cast<uint32_t>(index));
                    LoadVisibility(index);
                    WorkspaceProfilesUi::RefreshProfileSelector(window_);
                }
            });
}

void PreferencesDialog::LoadVisibility(int index) {
    const WorkspaceProfile* profile = window_.ProfileStore().ProfileAt(static_cast<uint32_t>(index));
    const uint16_t mask = profile ? profile->visible_components
                                  : ToMask(ComponentVisibility::All);
    for (const auto& [flag, check] : visibility_boxes_) {
        // Carregar a máscara não é edição do usuário: não pode gravar no perfil.
        const QSignalBlocker blocker(check);
        check->setChecked((mask & ToMask(flag)) != 0);
    }
}

void PreferencesDialog::SetupFooter() {
    ui->alwaysOnTop->setChecked(settings_.floating_always_on_top);
    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(ui->cancelBtn, &QPushButton::clicked, this, &PreferencesDialog::ResetToDefaults);
}

void PreferencesDialog::ResetToDefaults() {
    if (QMessageBox::question(this, tr("Restaurar padrões"),
                              tr("Voltar todas as preferências para os padrões de fábrica?")) !=
        QMessageBox::Yes) {
        return;
    }
    window_.SettingsStore().ResetToDefaults();
    // O snapshot local também volta ao padrão: senão o OK regravaria os valores antigos.
    settings_ = window_.SettingsStore().Settings();
    ui->autosaveEnabled->setChecked(settings_.autosave_enabled);
    ui->autosaveInterval->setValue(static_cast<int>(settings_.autosave_interval_seconds));
    ui->historyMb->setValue(static_cast<int>(settings_.history_max_megabytes));
    ui->historySteps->setValue(static_cast<int>(settings_.history_max_steps));
    ui->checkUpdatesOnStartup->setChecked(settings_.updates.check_on_startup);
    gpu_page_->SetSettings(settings_.display, settings_.gpu_device);
    ui->updateCheckStatus->clear();
    ui->alwaysOnTop->setChecked(settings_.floating_always_on_top);
    LoadAutoShape();
    LoadStartup();
    shortcuts_page_->SetRegistry(ShortcutRegistry());
    input_page_->SetSettings(InputSettings{});
    pressure_page_->SetCurve(DefaultPressureCurve());
    theme_page_->SetSpec(ThemePresets::SoftGraphite());
    interface_page_->Select(QString());
}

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

    QString theme_error;
    if (!theme_session_->Commit(ThemeStorage::DefaultFilePath(), &theme_error)) {
        QMessageBox::warning(&window_, tr("Tema não salvo"),
                             theme_error + tr("\nO tema anterior foi restaurado."));
    }
    WorkspaceProfilesUi::ApplyFloatingAlwaysOnTop(window_);
    CommitInterface();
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

bool PreferencesDialog::Show(StartMain& window) {
    PreferencesDialog dlg(window, &window);   // filho da janela: abre centrado e na frente dela
    const bool accepted = dlg.exec() == QDialog::Accepted;
    if (accepted) {
        dlg.CommitChanges();
    }
    return accepted;
}

} // namespace Draw
