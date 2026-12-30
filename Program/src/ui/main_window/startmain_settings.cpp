// StartMain — estado inicial e persistência: preferências (settings.bin), layout salvo, perfis de
// layout (F9b/F9c), atalhos (F12) e limites do histórico.

#include "startmain.h"
#include "../gpu/gpu_devices.hpp"
#include "../gpu/gpu_status.hpp"
#include "../gpu/gpu_dab_accelerator.hpp"
#include "../canvas/canvas_gpu_view.hpp"
#include "../common/wintab_support.hpp"
#include "../dialogs/update_checker.hpp"
#include "../tool_panels/tool_strip_order.hpp"
#include "../workspace/window_layout_builder.hpp"
#include "../workspace/workspace_profiles_ui.hpp"
#include <QTimer>

namespace {

// F37: espera a janela aparecer antes de consultar; a consulta em si é assíncrona.
constexpr int kUpdateCheckDelayMs = 1200;

} // namespace

void StartMain::InitializeDefaultStateAndPersistence() {
    const Draw::Color32 init_col(230, 40, 40, 255);
    color_wheel_widget_->SetColor(init_col);
    color_sliders_widget_->SetColor(init_col);
    brush_engine_.SetActiveColor(init_col);
    brush_engine_.SetStabilizerLevel(Draw::WindowLayoutBuilder::kDefaultStabilizerLevel);
    navigator_widget_->SetCanvas(canvas_);
    tool_panel_widget_->SetColors(init_col, color_wheel_widget_->SecondaryColor(), false);

    layout_store_.Initialize();
    tool_panel_widget_->SetBrushStateStore(&layout_store_.BrushStore());

    // F9a: idempotente — as preferencias ja foram carregadas no construtor (antes do Coop).
    settings_store_.Initialize();
    SetupToolStrip();

    Draw::LayoutSnapshot saved_layout;
    if (layout_store_.LoadWithLegacyFallback(saved_layout)) {
        Draw::WindowLayoutBuilder::ApplySnapshot(*this, saved_layout);
    }
    // F9b: perfis carregam DEPOIS do legado, para o Default de fabrica existir e o perfil ativo
    // sobrepor o draw_layout.bin (que continua sendo gravado pelo WorkspaceLayoutStore).
    InitializeWorkspaceProfiles();

    brush_engine_.SetParams(tool_panel_widget_->CurrentParams());
    Draw::WindowLayoutBuilder::ConnectLayoutPersistence(*this);

    connect(&autosave_manager_, &Draw::AutosaveManager::AutosaveTriggered, this, &StartMain::RunAutosave);
    connect(&autosave_manager_, &Draw::AutosaveManager::AllSnapshotsFinished, this, [this]() {
        if (canvas_widget_) {
            canvas_widget_->HideBusyOverlay();
        }
    });
    connect(&settings_store_, &Draw::UserSettingsStore::settingsChanged, this,
            &StartMain::ApplyUserSettings);
    ApplyUserSettings();

    QTimer::singleShot(100, this, [this]() {
        CheckRecoverySession();
    });

    // F37: aviso de atualização ao abrir. Assíncrono e só visual; nada é baixado.
    if (settings_store_.Settings().updates.check_on_startup) {
        QTimer::singleShot(kUpdateCheckDelayMs, this, [this]() {
            auto* checker = new Draw::UpdateChecker(this);
            checker->CheckAndNotify(this, QString::fromLatin1(DRAW_APP_VERSION));
        });
    }
}

void StartMain::SetupToolStrip() {
    Draw::ToolStripWidget* strip = tool_panel_widget_ ? tool_panel_widget_->GetToolStrip() : nullptr;
    if (!strip) {
        return;
    }
    // A conexão vem antes de SetOrder/SetFavorites: a poda de atalhos de pincéis apagados precisa
    // voltar para o disco já na abertura.
    connect(strip, &Draw::ToolStripWidget::favoritesChanged, this,
            [this](const std::vector<QString>& ids) {
                Draw::FavoritePresetsData favorites;
                favorites.preset_ids.reserve(ids.size());
                for (const QString& id : ids) {
                    favorites.preset_ids.push_back(id.toStdString());
                }
                settings_store_.SetFavoritePresets(favorites);
            });
    // F34e: a ordem única é a verdade da barra; o chunk DRAWFAV1 continua só com os atalhos.
    connect(strip, &Draw::ToolStripWidget::orderChanged, this,
            [this](const std::vector<Draw::ToolStripEntry>& entries) {
                Draw::ToolStripOrderData order;
                order.entries.reserve(entries.size());
                for (const Draw::ToolStripEntry& entry : entries) {
                    Draw::StripEntryData data;
                    data.is_favorite = entry.is_favorite;
                    data.key = entry.is_favorite
                        ? entry.preset_id.toStdString()
                        : std::string(Draw::ToolCategoryStorageId(entry.category));
                    order.entries.push_back(std::move(data));
                }
                settings_store_.SetStripOrder(order);
            });

    std::vector<Draw::ToolStripEntry> entries;
    for (const Draw::StripEntryData& data : settings_store_.Settings().strip_order.entries) {
        Draw::ToolStripEntry entry;
        entry.is_favorite = data.is_favorite;
        if (data.is_favorite) {
            entry.preset_id = QString::fromStdString(data.key);
        } else {
            const Draw::ToolCategory cat = Draw::ParseToolCategoryStorageId(data.key);
            if (std::string(Draw::ToolCategoryStorageId(cat)) != data.key) {
                continue;
            }
            entry.category = cat;
        }
        entries.push_back(std::move(entry));
    }
    if (entries.empty()) {
        // Upgrade da F34c (sem ordem unificada): os atalhos entram depois das ferramentas fixas.
        std::vector<QString> favorites;
        for (const std::string& preset_id : settings_store_.Settings().favorites.preset_ids) {
            favorites.push_back(QString::fromStdString(preset_id));
        }
        strip->SetFavorites(favorites);
    } else {
        strip->SetOrder(entries);
    }
}

void StartMain::ApplyHistoryLimits(Draw::HistoryManager& history) const {
    const Draw::UserSettings& s = settings_store_.Settings();
    history.SetMaxMemoryBytes(static_cast<size_t>(s.history_max_megabytes) * 1024u * 1024u);
    history.SetMaxSteps(static_cast<size_t>(s.history_max_steps));
}

void StartMain::ApplyUserSettings() {
    const Draw::UserSettings& s = settings_store_.Settings();
    // F59: escolhe a API da mesa (WinTab x Windows Ink) antes de qualquer traço desta sessão.
    Draw::ApplyWinTabPreference(s.input.use_wintab);
    // BETA: vista do canvas pela placa de vídeo (vale para todas as janelas de canvas).
    // A placa escolhida tem de valer antes de o contexto de OpenGL existir (a primeira vez que a
    // vista ou o carimbo usam a placa); depois disso a troca só vale ao reiniciar.
    Draw::Gpu::ApplyDevicePreference(QString::fromStdString(s.gpu_device.device_id));
    Draw::Gpu::Settings::Configure(s.display.gpu_view, s.display.gpu_stamp);
    // Os programas da placa são compilados já, com a janela no ar, e não no meio do primeiro traço.
    QTimer::singleShot(0, this, []() {
        if (Draw::GpuDabAccelerator* accelerator = Draw::GpuDabAccelerator::Shared()) {
            accelerator->WarmUp();
        }
    });
    // F12: atalhos personalizados valem para o teclado (KeymapManager) e para os menus.
    shortcuts_.ApplyOverrides(s.shortcut_overrides);
    shortcut_binder_.ApplyAll(shortcuts_);
    // F12: a dica das ferramentas fixas na faixa mostra as teclas agora vigentes.
    tool_panel_widget_->GetToolStrip()->SetShortcutRegistry(shortcuts_);
    tool_panel_widget_->SetBrushShortcutRegistry(shortcuts_);
    if (canvas_widget_) {
        ApplyHistoryLimits(canvas_widget_->History());
    }
    for (auto& doc : docs_) {
        if (doc.history) {
            ApplyHistoryLimits(*doc.history);
        }
    }
    if (s.autosave_enabled) {
        autosave_manager_.Start(static_cast<int>(s.autosave_interval_seconds) * 1000);
    } else {
        autosave_manager_.Stop();
    }
    // F23b: opcoes do balde salvas valem no painel e no canvas desde a abertura.
    tool_panel_widget_->SetBucketOptions(s.bucket);
    tool_panel_widget_->SetLineworkEraser(s.linework_eraser);
    tool_panel_widget_->SetWandOptions(s.wand);   // F23f
    tool_panel_widget_->GradientOptions()->SetLibrary(s.gradients);   // F55
    tool_panel_widget_->SetBrushPreviewShown(s.display.brush_preview);   // F40c
    tool_panel_widget_->SetRecentPresets(s.recent_brushes);               // F40b
    if (canvas_widget_) {
        canvas_widget_->SetBucketOptions(s.bucket);
        canvas_widget_->SetLineworkEraser(s.linework_eraser);
        canvas_widget_->SetWandOptions(s.wand);
        canvas_widget_->SetGradient(s.gradients.active, s.gradients.type);
        canvas_widget_->SetAutoShapeSettings(s.auto_shape);   // F26
        canvas_widget_->SetInputSettings(s.input);            // F48
        Draw::CanvasMaskOverlay::SetOn(*canvas_widget_, Draw::MaskView::Tint, s.display.mask_tint);   // F25
        emit maskViewChanged(Draw::MaskView::Tint, s.display.mask_tint);
    }
    color_wheel_widget_->SetShape(s.color_picker.wheel_shape);   // F43
    color_wheel_widget_->SetLoupeEnabled(s.color_picker.loupe);
}

void StartMain::BindMenuShortcut(Draw::ShortcutAction action, QAction* qaction) {
    shortcut_binder_.Bind(action, qaction, shortcuts_);
}

void StartMain::InitializeWorkspaceProfiles() {
    profile_store_.Initialize({}, Draw::WindowLayoutBuilder::FactorySnapshot());
    const Draw::WorkspaceProfile* active = profile_store_.ActiveProfile();
    if (!active) {
        return;
    }
    // Perfil nomeado (indice > 0) manda no layout; o Default (0) ja veio do draw_layout.bin, que
    // continua sendo o arquivo gravado com o perfil ativo (compatibilidade F0).
    if (profile_store_.ActiveIndex() != 0) {
        Draw::WindowLayoutBuilder::ApplySnapshot(*this, active->layout);
    }
    // Visibilidade sempre vem do perfil ativo (inclusive o Default): e o que o TAB nao persiste.
    Draw::WindowLayoutBuilder::ApplyVisibility(*this, active->visible_components);
    // F9b/F9c: ganchos de persistencia por perfil e aviso a QuickBar.
    // O perfil ativo e gravado no MESMO ponto que draw_layout.bin (hook do store), sem um segundo
    // conjunto de gatilhos: assim "escondi um painel e fechei" nunca se perde.
    layout_store_.SetPersistHook([this]() {
        Draw::WorkspaceProfilesUi::PersistActiveProfile(*this);
    });
    Draw::WorkspaceProfilesUi::Install(*this);
    Draw::WorkspaceProfilesUi::RefreshProfileSelector(*this);
    Draw::WorkspaceProfilesUi::ApplyFloatingAlwaysOnTop(*this);
}

bool StartMain::ApplyWorkspaceProfile(uint32_t index) {
    const Draw::WorkspaceProfile* profile = profile_store_.ProfileAt(index);
    if (!profile) {
        return false;
    }
    if (profile_store_.ActiveIndex() != index) {
        // Fecha a janela de perda do perfil que esta saindo: mudancas recentes (debounce) pertencem
        // a ELE, nao ao que sera aplicado agora. O flush dispara o hook, que grava no ativo atual.
        layout_store_.FlushPendingSave();
    }
    Draw::WindowLayoutBuilder::ApplySnapshot(*this, profile->layout);
    Draw::WindowLayoutBuilder::ApplyVisibility(*this, profile->visible_components);
    profile_store_.SetActive(index);
    return true;
}

uint32_t StartMain::SaveCurrentAsProfile(const std::string& name) {
    const Draw::LayoutSnapshot snapshot = Draw::WindowLayoutBuilder::CaptureSnapshot(*this);
    const uint16_t visible = Draw::WindowLayoutBuilder::CaptureVisibility(*this);
    return profile_store_.AddProfile(name, snapshot, visible);
}
