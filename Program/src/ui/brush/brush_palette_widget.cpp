#include "brush_palette_widget.hpp"
#include "../shortcuts/shortcut_registry.hpp"
#include "brush_icon_factory.hpp"
#include "brush_editor_dialog.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/elided_label.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <algorithm>
#include <chrono>

namespace Draw {

BrushPaletteWidget::BrushPaletteWidget(QWidget* parent)
    : QWidget(parent) {
    SetupUI();
}

void BrushPaletteWidget::SetupUI() {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* main_layout = new QVBoxLayout(this);
    main_layout->setContentsMargins(0, 0, 0, 0);
    main_layout->setSpacing(panel_m.brush_grid_spacing_px);

    auto* head_l = new QHBoxLayout();
    head_l->setContentsMargins(panel_m.brush_grid_margin_px, 0, panel_m.brush_grid_margin_px, 0);

    // No painel estreito o título cede, em vez de criar uma barra de rolagem.
    lbl_title_ = new ElidedLabel(GetCategoryTitle(current_category_), this);
    LiveTheme::Style(*lbl_title_, []() { return ThemeProject::ToolPanelTheme::PaletteHeaderTitleStyle(); });
    head_l->addWidget(lbl_title_);
    head_l->addStretch();

    btn_create_brush_ = new QPushButton(UiText::tr("+ Pincel"), this);
    btn_create_brush_->setFixedHeight(18);
    btn_create_brush_->setToolTip(UiText::tr("Criar novo pincel com imagem de ponta personalizada"));
    LiveTheme::Style(*btn_create_brush_, []() { return ThemeProject::ToolPanelTheme::CreateBrushButtonStyle(); });
    connect(btn_create_brush_, &QPushButton::clicked, this, &BrushPaletteWidget::OnCreateBrushClicked);
    head_l->addWidget(btn_create_brush_);

    btn_import_brushes_ = new QPushButton(UiText::tr("Importar"), this);
    btn_import_brushes_->setObjectName(QStringLiteral("brushPaletteImportBrushes"));
    btn_import_brushes_->setFixedHeight(btn_create_brush_->maximumHeight());
    btn_import_brushes_->setToolTip(
        UiText::tr("Importar pincéis do Photoshop (.abr), GIMP/Krita (.gbr, .gih) e do Krita (.kpp, .bundle)"));
    LiveTheme::Style(*btn_import_brushes_, []() { return ThemeProject::ToolPanelTheme::CreateBrushButtonStyle(); });
    connect(btn_import_brushes_, &QPushButton::clicked, this, &BrushPaletteWidget::OnImportBrushesClicked);
    head_l->addWidget(btn_import_brushes_);
    main_layout->addLayout(head_l);

    scroll_area_ = new QScrollArea(this);
    scroll_area_->setFixedHeight(panel_m.brush_grid_height_px);
    scroll_area_->setWidgetResizable(true);
    scroll_area_->setFrameShape(QFrame::NoFrame);

    grid_container_ = new QWidget(scroll_area_);
    grid_layout_ = new QGridLayout(grid_container_);
    grid_layout_->setContentsMargins(
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px);
    StyleIconGrid();
    // Lista mais alta que as linhas (painel esticado): as linhas ficam no topo, sem espaçar.
    grid_layout_->setAlignment(Qt::AlignTop);

    SetupFilterBar(main_layout);
    scroll_area_->setWidget(grid_container_);
    main_layout->addWidget(scroll_area_);
    SetupLists(main_layout);
    SetupPreview(main_layout);

    BuildToolGrid();
}

void BrushPaletteWidget::StyleIconGrid() {
    LiveTheme::Style(*scroll_area_, []() { return ThemeProject::ToolPanelTheme::BrushGridScrollStyle(); });
    LiveTheme::Style(*grid_container_, []() { return ThemeProject::ToolPanelTheme::BrushGridContainerStyle(); });
    grid_layout_->setSpacing(Theme::Active().metrics.panel.brush_grid_spacing_px);
}

void BrushPaletteWidget::SetGridStretch(bool stretch) {
    const int theme_height = Theme::Active().metrics.panel.brush_grid_height_px;
    if (stretch) {
        scroll_area_->setMinimumHeight(theme_height);
        scroll_area_->setMaximumHeight(QWIDGETSIZE_MAX);
        scroll_area_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        return;
    }
    scroll_area_->setFixedHeight(theme_height);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

void BrushPaletteWidget::UpdateHeaderTitle() {
    if (lbl_title_) {
        const List list = ShownList();
        lbl_title_->setText(list == List::Favorites ? UiText::tr("Favoritos")
                            : list == List::Recent  ? UiText::tr("Usados recentemente")
                                                    : GetCategoryTitle(current_category_));
    }
    if (btn_create_brush_) {
        btn_create_brush_->setVisible(current_category_ == ToolCategory::All ||
                                      IsPresetPlatformCategory(current_category_));
    }
}

void BrushPaletteWidget::SetCategoryFilter(ToolCategory cat) {
    LeaveList();   // o botão da barra mostra a sub-ferramenta dele
    if (current_category_ != cat) {
        current_category_ = cat;
        UpdateHeaderTitle();
        BuildToolGrid();

        bool tool_matches = false;
        if (active_preset_idx_ >= 0) {
            const auto* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(active_preset_idx_));
            tool_matches = (current_category_ == ToolCategory::All) ||
                           (preset && preset->tool_category == current_category_);
        } else {
            tool_matches = (current_category_ == ToolCategory::All ||
                            GetToolCategory(active_tool_id_) == current_category_);
        }

        if (!tool_matches) {
            ToolId def_id = GetDefaultToolForCategory(current_category_);
            SelectTool(def_id);
        }
    }
}

void BrushPaletteWidget::SelectTool(ToolId id) {
    active_tool_id_ = id;
    active_preset_idx_ = -1;
    LeaveList();

    ToolCategory cat = GetToolCategory(id);
    if (current_category_ != ToolCategory::All && current_category_ != cat) {
        current_category_ = cat;
        UpdateHeaderTitle();
        BuildToolGrid();
    } else {
        UpdateSelectionStyles();
    }
    emit toolSelected(id);
}

void BrushPaletteWidget::SelectPreset(int preset_idx) {
    if (preset_idx < 0) {
        return;
    }
    const auto* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(preset_idx));
    if (!preset) {
        return;   // preset apagado: não deixa a paleta num estado fantasma
    }
    active_preset_idx_ = preset_idx;
    active_tool_id_ = GetDefaultToolForCategory(preset->tool_category);

    const ToolCategory topic = preset->tool_category;
    if (IsPresetVisible(preset_idx) && ShownList() != List::Topic) {
        current_category_ = topic;   // a lista fica como está: não muda de ordem debaixo do ponteiro
        UpdateSelectionStyles();
        NotePresetUsed(*preset);
        emit brushPresetSelected(*preset);
        return;
    }
    LeaveList();
    if (current_category_ != ToolCategory::All && current_category_ != topic) {
        current_category_ = topic;
        UpdateHeaderTitle();
        BuildToolGrid();
    } else {
        UpdateSelectionStyles();
    }

    NotePresetUsed(*preset);
    emit brushPresetSelected(*preset);
}

std::string BrushPaletteWidget::ActivePresetId() const {
    if (active_preset_idx_ < 0) {
        return {};
    }
    if (const auto* p = BrushManager::Instance().GetPreset(static_cast<size_t>(active_preset_idx_))) {
        return p->id.empty() ? p->name : p->id;
    }
    return {};
}

bool BrushPaletteWidget::SelectPresetById(const std::string& preset_id) {
    if (preset_id.empty()) {
        return false;
    }
    const auto& presets = BrushManager::Instance().Presets();
    for (size_t i = 0; i < presets.size(); ++i) {
        const std::string key = presets[i].id.empty() ? presets[i].name : presets[i].id;
        if (key == preset_id) {
            SelectPreset(static_cast<int>(i));
            return true;
        }
    }
    return false;
}

bool BrushPaletteWidget::EditPresetById(const std::string& preset_id) {
    if (preset_id.empty()) {
        return false;
    }
    const auto& presets = BrushManager::Instance().Presets();
    for (size_t i = 0; i < presets.size(); ++i) {
        const std::string key = presets[i].id.empty() ? presets[i].name : presets[i].id;
        if (key == preset_id) {
            OpenPresetEditor(static_cast<int>(i));
            return true;
        }
    }
    return false;
}

void BrushPaletteWidget::RefreshPresets() {
    BuildToolGrid();
}

void BrushPaletteWidget::OnCellClicked(ToolId id, int preset_idx) {
    if (preset_idx >= 0) {
        SelectPreset(preset_idx);   // troca para o tópico do preset e emite brushPresetSelected
        return;
    }
    SelectTool(id);
}

void BrushPaletteWidget::OnCreateBrushClicked() {
    BrushPreset new_preset;
    const size_t next_idx = BrushManager::Instance().PresetCount() + 1;
    new_preset.id = "user_brush_" + std::to_string(next_idx) + "_" +
                    std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    new_preset.name = TranslateUiText("Draw::UiText", "Novo Pincel ") + std::to_string(next_idx);
    // F40: o pincel novo nasce na sub-ferramenta que o usuário está vendo.
    if (IsPresetPlatformCategory(current_category_)) {
        new_preset.tool_category = current_category_;
    }

    BrushEditorDialog dlg(new_preset, this);
    dlg.SetSelectionSource(selection_source_);
    dlg.SetShortcutRegistry(shortcut_registry_);
    if (dlg.exec() == QDialog::Accepted) {
        BrushPreset created = dlg.GetPreset();
        if (created.id.empty()) {
            created.id = new_preset.id;
        }
        BrushManager::Instance().AddPreset(created);
        SelectPreset(static_cast<int>(BrushManager::Instance().PresetCount() - 1));
        emit presetsChanged();
    }
}

// F34f: um só caminho para editar um preset existente (menu da paleta e menu do atalho da barra).
void BrushPaletteWidget::OpenPresetEditor(int preset_idx) {
    const auto* preset = BrushManager::Instance().GetPreset(static_cast<size_t>(preset_idx));
    if (!preset) {
        return;
    }
    const ToolCategory old_topic = preset->tool_category;
    BrushEditorDialog dlg(*preset, this);
    dlg.SetSelectionSource(selection_source_);
    dlg.SetShortcutRegistry(shortcut_registry_);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    BrushPreset edited = dlg.GetPreset();
    if (dlg.Duplicated()) {
        // F21c: "Duplicar" no editor cria um pincel novo em vez de sobrescrever.
        BrushManager::Instance().AddPreset(edited);
        SelectPreset(static_cast<int>(BrushManager::Instance().PresetCount() - 1));
        return;
    }
    BrushManager::Instance().UpdatePreset(static_cast<size_t>(preset_idx), edited);
    ShowChangedPreset(preset_idx, old_topic);
}

} // namespace Draw
