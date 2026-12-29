#include "brush_palette_widget.hpp"
#include "brush_shortcuts.hpp"
#include "../shortcuts/shortcut_registry.hpp"
#include "brush_import.hpp"
#include "brush_export.hpp"
#include "assets_pack_ui.hpp"
#include "texture_library_dialog.hpp"
#include "brush_icon_factory.hpp"
#include "brush_editor_dialog.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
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

    lbl_title_ = new QLabel(GetCategoryTitle(current_category_), this);
    lbl_title_->setStyleSheet(ThemeProject::ToolPanelTheme::PaletteHeaderTitleStyle());
    head_l->addWidget(lbl_title_);
    head_l->addStretch();

    btn_create_brush_ = new QPushButton(UiText::tr("+ Pincel"), this);
    btn_create_brush_->setFixedHeight(18);
    btn_create_brush_->setToolTip(UiText::tr("Criar novo pincel com imagem de ponta personalizada"));
    btn_create_brush_->setStyleSheet(ThemeProject::ToolPanelTheme::CreateBrushButtonStyle());
    connect(btn_create_brush_, &QPushButton::clicked, this, &BrushPaletteWidget::OnCreateBrushClicked);
    head_l->addWidget(btn_create_brush_);

    btn_import_brushes_ = new QPushButton(UiText::tr("Importar"), this);
    btn_import_brushes_->setObjectName(QStringLiteral("brushPaletteImportBrushes"));
    btn_import_brushes_->setFixedHeight(btn_create_brush_->maximumHeight());
    btn_import_brushes_->setToolTip(
        UiText::tr("Importar pincéis do Photoshop (.abr), GIMP/Krita (.gbr, .gih) e do Krita (.kpp, .bundle)"));
    btn_import_brushes_->setStyleSheet(ThemeProject::ToolPanelTheme::CreateBrushButtonStyle());
    connect(btn_import_brushes_, &QPushButton::clicked, this, &BrushPaletteWidget::OnImportBrushesClicked);
    head_l->addWidget(btn_import_brushes_);
    main_layout->addLayout(head_l);

    scroll_area_ = new QScrollArea(this);
    scroll_area_->setFixedHeight(panel_m.brush_grid_height_px);
    scroll_area_->setWidgetResizable(true);
    scroll_area_->setFrameShape(QFrame::NoFrame);
    scroll_area_->setStyleSheet(ThemeProject::ToolPanelTheme::BrushGridScrollStyle());

    grid_container_ = new QWidget(scroll_area_);
    grid_container_->setStyleSheet(ThemeProject::ToolPanelTheme::BrushGridContainerStyle());
    grid_layout_ = new QGridLayout(grid_container_);
    grid_layout_->setContentsMargins(
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px,
        panel_m.brush_grid_margin_px);
    grid_layout_->setSpacing(panel_m.brush_grid_spacing_px);
    // Lista mais alta que as linhas (painel esticado): as linhas ficam no topo, sem espaçar.
    grid_layout_->setAlignment(Qt::AlignTop);

    SetupFilterBar(main_layout);
    scroll_area_->setWidget(grid_container_);
    main_layout->addWidget(scroll_area_);
    SetupLists(main_layout);
    SetupPreview(main_layout);

    BuildToolGrid();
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

// SPEC-005/006: pontas de .abr, .gbr, .gih, .kpp e .bundle viram presets "Custom" (a ponta fica no pincel).
void BrushPaletteWidget::OnImportBrushesClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar Pincéis"), "", BrushImportFileFilter());
    if (path.isEmpty()) return;

    BrushImportReport report = ImportBrushFile(path);
    if (!report.ok) {
        QMessageBox::warning(this, UiText::tr("Importar Pincéis"), UiText::tr("Nenhum pincel importado.\n") + report.error);
        return;
    }

    auto& manager = BrushManager::Instance();
    const size_t first_new = manager.PresetCount();
    const int lost_shortcuts = DropTakenBrushShortcuts(
        report.presets, shortcut_registry_ ? *shortcut_registry_ : ShortcutRegistry());
    manager.AddPresets(report.presets);
    SelectPreset(static_cast<int>(first_new));   // importados ficam em Brush, como antes
    emit presetsChanged();

    QString summary = UiText::tr("%1 pincel(is) importado(s).").arg(report.presets.size());
    if (report.skipped_computed > 0) {
        summary += UiText::tr("\n%1 pincel(is) computado(s) ignorado(s): não têm ponta de imagem.")
                       .arg(report.skipped_computed);
    }
    if (report.skipped_invalid > 0) {
        summary += UiText::tr("\n%1 ponta(s) corrompida(s) ignorada(s).").arg(report.skipped_invalid);
    }
    const int gradients = add_gradients_ ? add_gradients_(report.gradients) : 0;   // F55
    if (gradients > 0) {
        summary += UiText::tr("\n%1 degradê(s) adicionado(s) à ferramenta Gradiente.").arg(gradients);
    }
    if (lost_shortcuts > 0) {
        summary += UiText::tr("\n%1 pincel(is) sem o atalho de teclado: a tecla já está em uso.")
                       .arg(lost_shortcuts);
    }
    if (!report.error.isEmpty()) {
        summary += "\n" + report.error;
    }
    QMessageBox::information(this, UiText::tr("Importar Pincéis"), summary);
}

// F40f: pacote .drawassets (pincéis, texturas e paletas); texturas já gravadas, pincéis e paletas
// entram pelas vias de sempre.
void BrushPaletteWidget::OnImportAssetsPackClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, UiText::tr("Importar Biblioteca"), "",
        UiText::tr("Pacote de Recursos DRAW (*.drawassets);;Todos os arquivos (*)"));
    if (path.isEmpty()) {
        return;
    }
    AssetsPackImportReport report = ImportAssetsPackFile(path);
    if (!report.ok) {
        QMessageBox::warning(this, UiText::tr("Importar Biblioteca"),
                             UiText::tr("Nenhum recurso importado.\n") + report.error);
        return;
    }
    auto& manager = BrushManager::Instance();
    const size_t first_new = manager.PresetCount();
    const int lost_shortcuts = DropTakenBrushShortcuts(
        report.presets, shortcut_registry_ ? *shortcut_registry_ : ShortcutRegistry());
    if (!report.presets.empty()) {
        manager.AddPresets(report.presets);
        SelectPreset(static_cast<int>(first_new));
        emit presetsChanged();
    }
    const int palettes = add_palettes_ ? add_palettes_(report.palettes) : 0;
    QString summary = UiText::tr("%1 pincel(is), %2 textura(s) e %3 paleta(s) importados.")
                          .arg(report.presets.size())
                          .arg(report.added_textures)
                          .arg(palettes);
    if (report.skipped_invalid > 0) {
        summary += UiText::tr("\n%1 entrada(s) corrompida(s) ignorada(s).").arg(report.skipped_invalid);
    }
    if (report.skipped_duplicates > 0) {
        summary += UiText::tr("\n%1 textura(s) repetida(s) ignorada(s).").arg(report.skipped_duplicates);
    }
    if (lost_shortcuts > 0) {
        summary += UiText::tr("\n%1 pincel(is) sem o atalho de teclado: a tecla já está em uso.")
                       .arg(lost_shortcuts);
    }
    QMessageBox::information(this, UiText::tr("Importar Biblioteca"), summary);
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

void BrushPaletteWidget::OnCellContextMenu(const QPoint& pos, ToolId id, int preset_idx) {
    Q_UNUSED(id);
    QMenu menu(this);
    menu.setStyleSheet(ThemeProject::ToolPanelTheme::ContextMenuStyle());

    menu.addAction(UiText::tr("Novo Pincel..."), this, &BrushPaletteWidget::OnCreateBrushClicked);
    menu.addAction(UiText::tr("Importar Pincéis (.drawbrush, .drawbrushes, .abr, .gbr, .gih, .kpp, .bundle)..."), this,
                   &BrushPaletteWidget::OnImportBrushesClicked);
    menu.addAction(UiText::tr("Exportar Pincéis Personalizados (.drawbrushes)..."), this,
                   [this]() {
                       ExportCustomBrushPackInteractive(this, own_gradients_ ? own_gradients_() : std::vector<GradientPreset>{});
                   });
    menu.addAction(UiText::tr("Biblioteca de Texturas..."), this, [this]() {
        TextureLibraryDialog dlg(this);
        dlg.exec();
    });
    menu.addAction(UiText::tr("Importar Biblioteca (.drawassets)..."), this,
                   &BrushPaletteWidget::OnImportAssetsPackClicked);
    menu.addAction(UiText::tr("Exportar Biblioteca (.drawassets)..."), this, [this]() {
        ExportAllAssetsPackInteractive(this, own_palettes_ ? own_palettes_() : std::vector<PaletteAsset>{});
    });

    AddRestoreRemovedAction(menu);

    QAction* show_preview = menu.addAction(UiText::tr("Mostrar Prévia do Pincel"), this, &BrushPaletteWidget::SetPreviewShown);
    show_preview->setCheckable(true);
    show_preview->setChecked(preview_shown_);

    if (preset_idx >= 0) {
        const auto* preset = BrushManager::Instance().GetPreset(preset_idx);
        if (preset) {
            menu.addSeparator();
            menu.addAction(UiText::tr("Configurações do Pincel..."), this,
                           [this, preset_idx]() { OpenPresetEditor(preset_idx); });
            AddRestoreBuiltinAction(menu, preset_idx);

            menu.addAction(UiText::tr("Duplicar Pincel"), this, [this, preset_idx]() {
                const size_t new_idx =
                    BrushManager::Instance().DuplicatePreset(static_cast<size_t>(preset_idx));
                SelectPreset(static_cast<int>(new_idx));
                emit presetsChanged();
            });

            AddFavoriteAction(menu, *preset);

            menu.addAction(UiText::tr("Exportar Pincel (.drawbrush)..."), this,
                           [this, preset]() { ExportBrushFileInteractive(this, *preset); });

            menu.addAction(UiText::tr("Excluir Pincel"), this, [this, preset_idx]() {
                const int active_before = active_preset_idx_;
                BrushManager::Instance().RemovePreset(preset_idx);
                if (active_before == preset_idx) {
                    active_preset_idx_ = -1;
                    active_tool_id_ = GetDefaultToolForCategory(current_category_);
                    BuildToolGrid();
                    emit toolSelected(active_tool_id_);
                } else {
                    if (active_before > preset_idx) {
                        --active_preset_idx_;
                    }
                    BuildToolGrid();
                }
                emit presetsChanged();   // F34c: o atalho do pincel apagado some
            });
        }
    }

    menu.exec(pos);
}

} // namespace Draw
