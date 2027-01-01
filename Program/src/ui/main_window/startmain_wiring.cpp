// StartMain — ligação dos sinais entre canvas, painéis, QuickBar e menus (feita uma vez, no
// construtor). A ORDEM das conexões importa: o Qt chama os slots na ordem em que foram ligados.

#include "startmain.h"
#include <memory>
#include "../shortcuts/keymap_manager.hpp"
#include "menu_builder.hpp"
#include "../preferences/preferences_dialog.hpp"
#include "../workspace/workspace_profiles_ui.hpp"
#include "../interface/layout_picker.hpp"
#include "../color/color_palette_widget.hpp"
#include "../color/recent_color_tracker.hpp"
#include "../brush/brush_selection_source.hpp"
#include "../canvas/canvas_busy_overlay.hpp"
#include "../canvas/canvas_selection_handler.hpp"
#include "../dialogs/selection_morph_dialog.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QStatusBar>

namespace {

constexpr int kRefusedNoticeMs = 5000;

} // namespace

void StartMain::ConnectUiActions() {
    ConnectCanvasAndBrushSignals();
    ConnectViewportAndMenuSignals();
}

void StartMain::ConnectCanvasAndBrushSignals() {
    connect(color_wheel_widget_, &Draw::ColorWheelWidget::colorChanged, this, &StartMain::OnColorAdjusted);
    connect(color_sliders_widget_, &Draw::ColorSlidersWidget::colorChanged, this, &StartMain::OnColorAdjusted);
    // F43: o formato escolhido na roda vai para o settings.bin.
    connect(color_wheel_widget_, &Draw::ColorWheelWidget::shapeChanged, &settings_store_,
            &Draw::UserSettingsStore::UpdateColorWheelShape);
    connect(color_wheel_widget_, &Draw::ColorWheelWidget::loupeEnabledChanged, &settings_store_,
            &Draw::UserSettingsStore::UpdateColorLoupe);
    connect(color_wheel_widget_, &Draw::ColorWheelWidget::loupeEnabledChanged, canvas_widget_,
            [canvas = canvas_widget_](bool on) { Draw::CanvasEyedropperHandler::SetLoupeEnabled(*canvas, on); });
    // F40f: as paletas nomeadas da pessoa entram no pacote .drawassets (exportar todos e importar).
    tool_panel_widget_->SetPaletteExchange(
        [this]() { return settings_store_.Palettes().palettes; },
        [this](const std::vector<Draw::PaletteAsset>& incoming) {
            Draw::PaletteLibrary library = settings_store_.Palettes();
            const int added = Draw::AddPaletteAssets(library, incoming);
            if (added > 0) {
                settings_store_.UpdatePaletteLibrary(library);
            }
            return added;
        });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::brushPreviewShownChanged, &settings_store_,
            &Draw::UserSettingsStore::UpdateBrushPreview);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::presetUsed, &settings_store_,
            &Draw::UserSettingsStore::AddRecentBrush);
    connect(scratchpad_widget_, &Draw::ScratchpadWidget::colorSampled, this, &StartMain::OnColorAdjusted);

    connect(tool_panel_widget_, &Draw::ToolPanelWidget::toolChanged, canvas_widget_, &Draw::CanvasWidget::SetActiveTool);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::moveNudgeRequested, canvas_widget_, &Draw::CanvasWidget::MoveActiveLayer);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::selectionFillChanged, canvas_widget_, &Draw::CanvasWidget::SetSelectionFilled);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::selectionMorphRequested, this,
            [this](bool expand) {
                if (!canvas_widget_) {
                    return;
                }
                auto canvas = canvas_widget_->GetCanvas();
                if (!canvas || !canvas->GetSelection().HasSelection()) {
                    return;
                }
                Draw::SelectionMorphDialog dialog(expand, this);
                if (dialog.exec() != QDialog::Accepted) {
                    return;
                }
                const int32_t pixels = dialog.Pixels();
                Draw::CanvasSelectionHandler::MorphSelection(
                    *canvas_widget_, expand ? pixels : -pixels, dialog.RoundCorner());
            });
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::activeLayerTypeChanged, tool_panel_widget_, [this](Draw::LayerType type) {
        // F25: na máscara do Linework se pinta com as ferramentas comuns.
        const auto canvas = canvas_widget_ ? canvas_widget_->GetCanvas() : nullptr;
        const Draw::Layer* active = canvas ? canvas->ActiveLayer() : nullptr;
        tool_panel_widget_->SetLayerMode(active && active->PaintsOnMask() ? Draw::LayerType::Raster : type);
    });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::lineworkWeightChanged, canvas_widget_, &Draw::CanvasWidget::SetLineworkWeight);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::lineworkEraserChanged, this,
            [this](const Draw::LineworkEraserSettings& eraser) {
                canvas_widget_->SetLineworkEraser(eraser);
                settings_store_.UpdateLineworkEraser(eraser);
            });
    // F41c/F41d: o painel escolhe o tipo da guia; o canvas avisa quando a Régua ou o atalho o mudam.
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::guideKindChanged, canvas_widget_,
            [this](Draw::GuideKind kind) { Draw::CanvasGuideHandler::SetKind(*canvas_widget_, kind); });
    connect(canvas_widget_, &Draw::CanvasWidget::guideKindChanged, tool_panel_widget_,
            &Draw::ToolPanelWidget::SetGuideKind);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::rulerRemovalRequested, canvas_widget_, [this](bool all) {
        all ? Draw::CanvasGuideHandler::RemoveAllRulers(*canvas_widget_)
            : Draw::CanvasGuideHandler::RemoveSelectedRuler(*canvas_widget_);
    });
    // F41e: o mesmo para a simetria.
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::symmetryChanged, canvas_widget_,
            [this](const Draw::SymmetrySettings& settings) {
                Draw::CanvasSymmetryHandler::Apply(*canvas_widget_, settings);
            });
    connect(canvas_widget_, &Draw::CanvasWidget::symmetryChanged, tool_panel_widget_,
            &Draw::ToolPanelWidget::SetSymmetry);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::looseLineRequested, canvas_widget_, [this](bool add) {
        add ? Draw::CanvasSymmetryHandler::AddLooseLine(*canvas_widget_)
            : Draw::CanvasSymmetryHandler::RemoveSelectedLooseLine(*canvas_widget_);
    });
    // F22: opções e botões da sessão de liquify.
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::liquifyBrushChanged, canvas_widget_,
            [this](const Draw::LiquifyBrush& brush) { Draw::CanvasLiquifyHandler::SetBrush(*canvas_widget_, brush); });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::liquifyTargetsChanged, canvas_widget_,
            [this](Draw::LiquifyTargets targets) {
                Draw::CanvasLiquifyHandler::SetTargets(*canvas_widget_, targets);
            });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::liquifyAdjustRequested, canvas_widget_,
            [this](double amount) { Draw::CanvasLiquifyHandler::Adjust(*canvas_widget_, amount); });
    connect(canvas_widget_, &Draw::CanvasWidget::liquifyAdjustChanged, tool_panel_widget_,
            &Draw::ToolPanelWidget::ShowLiquifyAdjust);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::liquifyCommandRequested, canvas_widget_,
            [this](Draw::LiquifyCommand command) {
                switch (command) {
                    case Draw::LiquifyCommand::Apply:
                        Draw::CanvasLiquifyHandler::Apply(*canvas_widget_);
                        break;
                    case Draw::LiquifyCommand::Cancel:
                        Draw::CanvasLiquifyHandler::Cancel(*canvas_widget_);
                        break;
                    case Draw::LiquifyCommand::RestoreAll:
                        Draw::CanvasLiquifyHandler::RestoreAll(*canvas_widget_);
                        break;
                }
            });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::shapeSettingsChanged, canvas_widget_,
            [this](const Draw::ShapeSettings& settings) {
                Draw::CanvasShapeHandler::SetSettings(*canvas_widget_, settings);   // F54
            });
    connect(tool_panel_widget_->GradientOptions(), &Draw::GradientEditor::changed, this,
            [this](const Draw::GradientLibrary& gradients) {   // F55
                canvas_widget_->SetGradient(gradients.active, gradients.type);
                settings_store_.UpdateGradients(gradients);
            });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::bucketOptionsChanged, this,
            [this](const Draw::BucketSettings& options) {
                canvas_widget_->SetBucketOptions(options);
                settings_store_.UpdateBucketOptions(options);
            });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::wandOptionsChanged, this,
            [this](const Draw::BucketSettings& options) {
                canvas_widget_->SetWandOptions(options);
                settings_store_.UpdateWandOptions(options);
            });
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::paramsChanged, this, &StartMain::OnBrushParamsChanged);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::stabilizerChanged, this, &StartMain::OnStabilizerChanged);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::swapColorsRequested, color_wheel_widget_, &Draw::ColorWheelWidget::SwapColors);
    connect(tool_panel_widget_, &Draw::ToolPanelWidget::transparentToggled, color_wheel_widget_, &Draw::ColorWheelWidget::ToggleTransparent);
    connect(canvas_widget_, &Draw::CanvasWidget::brushParamsChanged, tool_panel_widget_, &Draw::ToolPanelWidget::SetBrushParams);

    // F21d: "Da seleção" no editor de pincel desenha a ponta/textura a partir do documento aberto.
    tool_panel_widget_->SetSelectionSource([this](bool texture) -> std::shared_ptr<Draw::BrushTip> {
        if (!canvas_widget_) {
            return nullptr;
        }
        const std::shared_ptr<Draw::Canvas> canvas = canvas_widget_->GetCanvas();
        if (!canvas) {
            return nullptr;
        }
        return Draw::BrushMaskFromSelection(*canvas, texture);
    });

    connect(layer_panel_widget_, &Draw::LayerPanelWidget::layerChanged, canvas_widget_, &Draw::CanvasWidget::RecompositeAll);
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::actionRefused, this, [this](const QString& reason) {
        statusBar()->showMessage(reason, kRefusedNoticeMs);
        Draw::CanvasBusyOverlay* overlay = canvas_widget_->BusyOverlay();
        if (overlay && overlay->ProgressPercent() < 0) {   // não cobre um progresso em andamento
            overlay->ShowNotice(reason, Draw::BusyTone::Warning, kRefusedNoticeMs);
        }
    });
    // F25: a máscara na tela acompanha a camada ativa e o alvo do pincel.
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::activeLayerTypeChanged, canvas_widget_,
            [this]() { Draw::CanvasMaskOverlay::OnTargetChanged(*canvas_widget_); });
    // F25: com a máscara como alvo de pintura, a roda de cores mostra só os valores em cinza.
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::activeLayerTypeChanged, this, [this]() {
        if (!color_wheel_widget_) {
            return;
        }
        const auto canvas = canvas_widget_ ? canvas_widget_->GetCanvas() : nullptr;
        const Draw::Layer* active = canvas ? canvas->ActiveLayer() : nullptr;
        color_wheel_widget_->SetGrayscale(active && active->PaintsOnMask());
    });
    layer_panel_widget_->SetMaskHooks(Draw::LayerMaskHooks{
        .is_view_on = [this](Draw::MaskView view) { return Draw::CanvasMaskOverlay::IsOn(*canvas_widget_, view); },
        .set_view = [this](Draw::MaskView view, bool on) { SetMaskView(view, on); },
        .select = [this](const Draw::Selection& selection) {
            Draw::CanvasSelectionHandler::ReplaceSelection(*canvas_widget_, selection, DRAW_UI_TEXT("Draw::UiText", "Selecionar pela Máscara"));
        }});
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::layerAppearanceChanged, canvas_widget_, &Draw::CanvasWidget::RecompositeAppearance);
    // Pintou: a cor que estava sendo acertada fica nas recentes.
    connect(canvas_widget_, &Draw::CanvasWidget::strokeFinished, recent_color_tracker_,
            [this]() { recent_color_tracker_->Used(brush_engine_.ActiveColor()); });
    connect(canvas_widget_, &Draw::CanvasWidget::colorPicked, this, &StartMain::OnUserColorPicked);
    connect(canvas_widget_, &Draw::CanvasWidget::colorPreviewed, this, &StartMain::OnColorChanged);
    if (color_palette_widget_) {
        connect(color_palette_widget_, &Draw::ColorPaletteWidget::colorPicked,
                this, &StartMain::OnUserColorPicked);
    }
    connect(canvas_widget_, &Draw::CanvasWidget::viewportChanged, this, &StartMain::OnViewportChanged);
    connect(canvas_widget_, &Draw::CanvasWidget::cursorMoved, this, &StartMain::OnCursorMoved);
    connect(canvas_widget_, &Draw::CanvasWidget::canvasContextMenuRequested,
            this, &StartMain::ShowCanvasContextMenu);
    connect(canvas_widget_, &Draw::CanvasWidget::compositeUpdated, navigator_widget_, &Draw::NavigatorWidget::UpdateThumbnail);

    auto update_nav = [this]() {
        navigator_widget_->UpdateThumbnail(canvas_widget_->CompositeImage());
        if (status_dim_label_ && canvas_) {
            status_dim_label_->setText(QString("%1 × %2 px").arg(canvas_->Width()).arg(canvas_->Height()));
        }
    };
    connect(canvas_widget_, &Draw::CanvasWidget::strokeFinished, this, update_nav);
    connect(canvas_widget_, &Draw::CanvasWidget::canvasCropped, this, update_nav);
    connect(canvas_widget_, &Draw::CanvasWidget::strokeFinished, this, &StartMain::OnDocumentModified);
    connect(canvas_widget_, &Draw::CanvasWidget::canvasCropped, this, &StartMain::OnDocumentModified);
    connect(canvas_widget_, &Draw::CanvasWidget::historyChanged, this, &StartMain::OnDocumentModified);
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::layerChanged, this, &StartMain::OnDocumentModified);
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::layerAppearanceChanged, this, &StartMain::OnDocumentModified);
    connect(layer_panel_widget_, &Draw::LayerPanelWidget::layerMetadataChanged, this, &StartMain::OnDocumentModified);
}

void StartMain::ConnectViewportAndMenuSignals() {
    connect(navigator_widget_, &Draw::NavigatorWidget::zoomChanged, canvas_widget_, &Draw::CanvasWidget::SetZoom);
    connect(navigator_widget_, &Draw::NavigatorWidget::rotationChanged, canvas_widget_, &Draw::CanvasWidget::SetRotationDegrees);
    connect(navigator_widget_, &Draw::NavigatorWidget::panChanged, canvas_widget_, &Draw::CanvasWidget::SetPan);
    connect(navigator_widget_, &Draw::NavigatorWidget::flipToggled, canvas_widget_, &Draw::CanvasWidget::ToggleFlip);

    connect(quick_bar_widget_, &Draw::QuickBarWidget::newRequested, this, &StartMain::OnNewFile);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::openRequested, this, &StartMain::OnOpenFile);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::saveRequested, this, &StartMain::OnSaveFile);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::undoRequested, canvas_widget_, &Draw::CanvasWidget::Undo);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::redoRequested, canvas_widget_, &Draw::CanvasWidget::Redo);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::zoomInRequested, canvas_widget_, &Draw::CanvasWidget::ZoomIn);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::zoomOutRequested, canvas_widget_, &Draw::CanvasWidget::ZoomOut);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::zoomResetRequested, canvas_widget_, &Draw::CanvasWidget::ZoomReset);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::rotateCcwRequested, canvas_widget_, &Draw::CanvasWidget::RotateCCW);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::rotateCwRequested, canvas_widget_, &Draw::CanvasWidget::RotateCW);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::rotateResetRequested, canvas_widget_, &Draw::CanvasWidget::RotateReset);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::flipToggled, canvas_widget_, &Draw::CanvasWidget::ToggleFlip);
    connect(quick_bar_widget_, &Draw::QuickBarWidget::floatToggled, this, &StartMain::ToggleFloatingCanvas);
    connect(this, &StartMain::floatingCanvasChanged, quick_bar_widget_, &Draw::QuickBarWidget::SetCanvasFloating);

    // F9b: seletor de Layout na QuickBar. A lista e sempre relida do WorkspaceProfileStore.
    connect(quick_bar_widget_, &Draw::QuickBarWidget::profileSelected, this, [this](int index) {
        if (!Draw::Zones::PickLayout(*this, index)) {
            ApplyWorkspaceProfile(static_cast<uint32_t>(index));
        }
    });
    connect(quick_bar_widget_, &Draw::QuickBarWidget::saveProfileRequested, this, [this]() {
        if (Draw::Zones::AskAndSaveLayout(*this)) {
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, Draw::UiText::tr("Salvar layout como"), Draw::UiText::tr("Nome do perfil:"), QLineEdit::Normal, QString(), &ok);
        if (!ok || name.trimmed().isEmpty()) {
            return;
        }
        if (SaveCurrentAsProfile(name.trimmed().toStdString()) ==
            Draw::WorkspaceProfileIO::kNoProfile) {
            QMessageBox::warning(this, Draw::UiText::tr("Perfil não criado"),
                                 Draw::UiText::tr("Nome vazio, já usado, ou limite de perfis atingido."));
            return;
        }
        Draw::WorkspaceProfilesUi::RefreshProfileSelector(*this);
    });
    connect(quick_bar_widget_, &Draw::QuickBarWidget::manageProfilesRequested, this, [this]() {
        Draw::PreferencesDialog::Show(*this, Draw::PreferencesDialog::Opening::Layouts);
    });

    connect(canvas_widget_, &Draw::CanvasWidget::historyChanged, layer_panel_widget_, &Draw::LayerPanelWidget::OnHistoryChanged);
    connect(canvas_widget_, &Draw::CanvasWidget::strokeFinished, layer_panel_widget_, &Draw::LayerPanelWidget::UpdateThumbnails);

    Draw::MenuBuilder::BuildMenus(*this);
    keymap_manager_ = new Draw::KeymapManager(this, this);
    // F48: botões da caneta configurados como atalho ou borracha enquanto segura.
    connect(canvas_widget_, &Draw::CanvasWidget::penShortcutRequested, keymap_manager_,
            &Draw::KeymapManager::Trigger);
    // Só alterna se a borracha ainda não estava ativa; ao soltar, desfaz só o que o aperto fez.
    auto eraser_toggled = std::make_shared<bool>(false);
    connect(canvas_widget_, &Draw::CanvasWidget::penEraserHoldChanged, this,
            [this, eraser_toggled](bool held) {
                auto* panel = GetToolPanelWidget();
                if (!panel) {
                    return;
                }
                if (held) {
                    *eraser_toggled = panel->CurrentToolId() != Draw::ToolId::Eraser;
                }
                if (*eraser_toggled) {
                    panel->ToggleEraser();
                }
                if (!held) {
                    *eraser_toggled = false;
                }
            });
}
