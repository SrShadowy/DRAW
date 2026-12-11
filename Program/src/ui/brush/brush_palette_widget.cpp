#include "brush_palette_widget.hpp"
#include "brush_import.hpp"
#include "brush_icon_factory.hpp"
#include "brush_editor_dialog.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../../io/brush_file.hpp"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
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

    btn_create_brush_ = new QPushButton("+ Pincel", this);
    btn_create_brush_->setFixedHeight(18);
    btn_create_brush_->setToolTip("Criar novo pincel com imagem de ponta personalizada");
    btn_create_brush_->setStyleSheet(ThemeProject::ToolPanelTheme::CreateBrushButtonStyle());
    connect(btn_create_brush_, &QPushButton::clicked, this, &BrushPaletteWidget::OnCreateBrushClicked);
    head_l->addWidget(btn_create_brush_);

    btn_import_brushes_ = new QPushButton("Importar", this);
    btn_import_brushes_->setObjectName(QStringLiteral("brushPaletteImportBrushes"));
    btn_import_brushes_->setFixedHeight(btn_create_brush_->maximumHeight());
    btn_import_brushes_->setToolTip(
        "Importar pincéis do Photoshop (.abr), GIMP/Krita (.gbr, .gih) e do Krita (.kpp, .bundle)");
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

    scroll_area_->setWidget(grid_container_);
    main_layout->addWidget(scroll_area_);

    BuildToolGrid();
}

void BrushPaletteWidget::UpdateHeaderTitle() {
    if (lbl_title_) {
        lbl_title_->setText(GetCategoryTitle(current_category_));
    }
    if (btn_create_brush_) {
        btn_create_brush_->setVisible(current_category_ == ToolCategory::Brush || current_category_ == ToolCategory::All);
    }
}

void BrushPaletteWidget::SetCategoryFilter(ToolCategory cat) {
    if (current_category_ != cat) {
        current_category_ = cat;
        UpdateHeaderTitle();
        BuildToolGrid();

        bool tool_matches = false;
        if (current_category_ == ToolCategory::Brush && active_preset_idx_ >= 0) {
            tool_matches = true;
        } else {
            tool_matches = (current_category_ == ToolCategory::All || GetToolCategory(active_tool_id_) == current_category_);
        }

        if (!tool_matches) {
            ToolId def_id = GetDefaultToolForCategory(current_category_);
            SelectTool(def_id);
        }
    }
}

void BrushPaletteWidget::BuildToolGrid() {
    while (QLayoutItem* item = grid_layout_->takeAt(0)) {
        if (item->widget()) {
            delete item->widget();
        }
        delete item;
    }
    cells_.clear();

    int row = 0;
    int col = 0;
    const int max_cols = 2;

    for (const auto& item : palette_.Tools()) {
        if (!CategoryShowsTool(item.id)) {
            continue;
        }

        bool is_sel = IsSelectionTool(item.id);
        bool is_active = (item.id == active_tool_id_ && active_preset_idx_ < 0);
        QIcon icon = BrushIconFactory::GetIcon(item.id, 14);
        QString short_name = GetToolShortName(item.id);

        auto* cell = new BrushCellWidget(item.id, -1, short_name, icon, is_sel, is_active, grid_container_);
        connect(cell, &BrushCellWidget::cellClicked, this, &BrushPaletteWidget::OnCellClicked);
        connect(cell, &BrushCellWidget::cellContextMenu, this, &BrushPaletteWidget::OnCellContextMenu);

        cells_.push_back(cell);
        grid_layout_->addWidget(cell, row, col);

        ++col;
        if (col >= max_cols) {
            col = 0;
            ++row;
        }
    }

    if (current_category_ == ToolCategory::Brush || current_category_ == ToolCategory::All) {
        auto& bm = BrushManager::Instance();
        for (size_t i = 0; i < bm.PresetCount(); ++i) {
            const auto* preset = bm.GetPreset(i);
            if (!preset) {
                continue;
            }

            int p_idx = static_cast<int>(i);
            bool is_active = (active_preset_idx_ == p_idx);
            QIcon icon = BrushIconFactory::GetPresetIcon(*preset);
            QString short_name = QString::fromStdString(preset->name).left(10);

            auto* cell = new BrushCellWidget(ToolId::Brush, p_idx, short_name, icon, false, is_active, grid_container_);
            connect(cell, &BrushCellWidget::cellClicked, this, &BrushPaletteWidget::OnCellClicked);
            connect(cell, &BrushCellWidget::cellContextMenu, this, &BrushPaletteWidget::OnCellContextMenu);

            cells_.push_back(cell);
            grid_layout_->addWidget(cell, row, col);

            ++col;
            if (col >= max_cols) {
                col = 0;
                ++row;
            }
        }
    }

    UpdateSelectionStyles();
}

bool BrushPaletteWidget::CategoryShowsTool(ToolId id) const {
    const ToolCategory cat = GetToolCategory(id);
    if (current_category_ == ToolCategory::All) {
        return cat != ToolCategory::Linework;   // "Todas" = ferramentas raster
    }
    return cat == current_category_;
}

void BrushPaletteWidget::UpdateSelectionStyles() {
    for (auto* cell : cells_) {
        if (!cell) {
            continue;
        }
        if (active_preset_idx_ >= 0) {
            cell->SetSelected(cell->GetPresetIdx() == active_preset_idx_);
        } else {
            cell->SetSelected(cell->GetToolId() == active_tool_id_ && cell->GetPresetIdx() < 0);
        }
    }
}

void BrushPaletteWidget::SelectTool(ToolId id) {
    active_tool_id_ = id;
    active_preset_idx_ = -1;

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
    active_preset_idx_ = preset_idx;
    active_tool_id_ = ToolId::Brush;

    if (current_category_ != ToolCategory::All && current_category_ != ToolCategory::Brush) {
        current_category_ = ToolCategory::Brush;
        UpdateHeaderTitle();
        BuildToolGrid();
    } else {
        UpdateSelectionStyles();
    }

    if (const auto* p = BrushManager::Instance().GetPreset(preset_idx)) {
        emit brushPresetSelected(*p);
    }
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

void BrushPaletteWidget::RefreshPresets() {
    BuildToolGrid();
}

void BrushPaletteWidget::OnCellClicked(ToolId id, int preset_idx) {
    active_tool_id_ = id;
    active_preset_idx_ = preset_idx;
    UpdateSelectionStyles();

    if (preset_idx >= 0) {
        if (const auto* p = BrushManager::Instance().GetPreset(preset_idx)) {
            emit brushPresetSelected(*p);
        }
    } else {
        emit toolSelected(id);
    }
}

void BrushPaletteWidget::OnCreateBrushClicked() {
    BrushPreset new_preset;
    const size_t next_idx = BrushManager::Instance().PresetCount() + 1;
    new_preset.id = "user_brush_" + std::to_string(next_idx) + "_" +
                    std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    new_preset.name = "Novo Pincel " + std::to_string(next_idx);

    BrushEditorDialog dlg(new_preset, this);
    dlg.SetSelectionSource(selection_source_);
    if (dlg.exec() == QDialog::Accepted) {
        BrushPreset created = dlg.GetPreset();
        if (created.id.empty()) {
            created.id = new_preset.id;
        }
        BrushManager::Instance().AddPreset(created);
        BuildToolGrid();
        OnCellClicked(ToolId::Brush, static_cast<int>(BrushManager::Instance().PresetCount() - 1));
    }
}

// SPEC-005/006: pontas de .abr, .gbr, .gih, .kpp e .bundle viram presets "Custom" com a ponta em PNG.
void BrushPaletteWidget::OnImportBrushesClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Importar Pincéis", "", BrushImportFileFilter());
    if (path.isEmpty()) return;

    const QString tips_dir =
        QDir(QString::fromStdString(BrushManager::ConfigDirectory())).filePath(QStringLiteral("tips"));
    const BrushImportReport report = ImportBrushFile(path, tips_dir);
    if (!report.ok) {
        QMessageBox::warning(this, "Importar Pincéis", "Nenhum pincel importado.\n" + report.error);
        return;
    }

    auto& manager = BrushManager::Instance();
    const size_t first_new = manager.PresetCount();
    manager.AddPresets(report.presets);
    BuildToolGrid();
    OnCellClicked(ToolId::Brush, static_cast<int>(first_new));

    QString summary = QString("%1 pincel(is) importado(s).").arg(report.presets.size());
    if (report.skipped_computed > 0) {
        summary += QString("\n%1 pincel(is) computado(s) ignorado(s): não têm ponta de imagem.")
                       .arg(report.skipped_computed);
    }
    if (report.skipped_invalid > 0) {
        summary += QString("\n%1 ponta(s) corrompida(s) ignorada(s).").arg(report.skipped_invalid);
    }
    if (!report.error.isEmpty()) {
        summary += "\n" + report.error;
    }
    QMessageBox::information(this, "Importar Pincéis", summary);
}

void BrushPaletteWidget::OnCellContextMenu(const QPoint& pos, ToolId id, int preset_idx) {
    Q_UNUSED(id);
    QMenu menu(this);
    menu.setStyleSheet(ThemeProject::ToolPanelTheme::ContextMenuStyle());

    menu.addAction("Novo Pincel...", this, &BrushPaletteWidget::OnCreateBrushClicked);
    menu.addAction("Importar Pincéis (.drawbrush, .abr, .gbr, .gih, .kpp, .bundle)...", this,
                   &BrushPaletteWidget::OnImportBrushesClicked);

    if (preset_idx >= 0) {
        const auto* preset = BrushManager::Instance().GetPreset(preset_idx);
        if (preset) {
            menu.addSeparator();
            menu.addAction("Configurações do Pincel...", this, [this, preset, preset_idx]() {
                BrushEditorDialog dlg(*preset, this);
                dlg.SetSelectionSource(selection_source_);
                if (dlg.exec() == QDialog::Accepted) {
                    BrushPreset edited = dlg.GetPreset();
                    if (dlg.Duplicated()) {
                        // F21c: "Duplicar" no editor cria um pincel novo em vez de sobrescrever.
                        BrushManager::Instance().AddPreset(edited);
                        BuildToolGrid();
                        OnCellClicked(ToolId::Brush,
                                      static_cast<int>(BrushManager::Instance().PresetCount() - 1));
                    } else {
                        BrushManager::Instance().UpdatePreset(preset_idx, edited);
                        BuildToolGrid();
                        emit brushPresetModified(edited);
                    }
                }
            });

            menu.addAction("Duplicar Pincel", this, [this, preset_idx]() {
                BrushManager::Instance().DuplicatePreset(static_cast<size_t>(preset_idx));
                BuildToolGrid();
            });

            menu.addAction("Exportar Pincel (.drawbrush)...", this, [this, preset]() {
                QString path = QFileDialog::getSaveFileName(
                    this, "Exportar Pincel", QString::fromStdString(preset->name) + ".drawbrush",
                    "Pincel DRAW (*.drawbrush)");
                if (path.isEmpty()) {
                    return;
                }
                if (QFileInfo(path).suffix().isEmpty()) {
                    path += ".drawbrush";
                }
                if (!SaveBrushFile(path.toStdString(), *preset)) {
                    QMessageBox::warning(this, "Exportar Pincel",
                                         "Não foi possível gravar o arquivo .drawbrush.");
                }
            });

            menu.addAction("Excluir Pincel", this, [this, preset_idx]() {
                BrushManager::Instance().RemovePreset(preset_idx);
                active_preset_idx_ = -1;
                active_tool_id_ = ToolId::Brush;
                BuildToolGrid();
                emit toolSelected(ToolId::Brush);
            });
        }
    }

    menu.exec(pos);
}

} // namespace Draw
