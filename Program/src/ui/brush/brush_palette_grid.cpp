// F40 — montagem da grade da paleta: ferramentas da sub-ferramenta, presets do mesmo tópico e o
// filtro por nome/tag. Separado de brush_palette_widget.cpp para manter os arquivos no teto.
#include "brush_palette_widget.hpp"
#include "brush_palette_filter.hpp"
#include "brush_icon_factory.hpp"
#include "brush_preset_drag.hpp"
#include "../theme/theme.hpp"
#include "../../brush/brush_manager.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

constexpr int kMinFilterBarHeightPx = 25;
constexpr int kFilterBarSpacingPx = 4;
constexpr int kPresetGridColumns = 2;
constexpr int kTagFilterMinChars = 8;   // tag longa não alarga o painel inteiro

// F40: dica com o nome inteiro e as tags (o rótulo da célula pode ser cortado pela largura).
QString PresetTooltip(const BrushPreset& preset) {
    QString text = QString::fromStdString(preset.name);
    if (!preset.tags.empty()) {
        text += "\nTags: " + QString::fromStdString(JoinBrushTags(preset.tags));
    }
    return text;
}

} // namespace

void BrushPaletteWidget::SetupFilterBar(QVBoxLayout* layout) {
    const auto& panel_m = Theme::Active().metrics.panel;
    auto* row = new QHBoxLayout();
    row->setContentsMargins(panel_m.brush_grid_margin_px, 0, panel_m.brush_grid_margin_px, 0);
    row->setSpacing(kFilterBarSpacingPx);

    edit_search_ = new QLineEdit(this);
    edit_search_->setObjectName(QStringLiteral("brushPaletteSearch"));
    edit_search_->setPlaceholderText(QStringLiteral("Buscar pincel ou tag..."));
    edit_search_->setClearButtonEnabled(true);
    // Mínimo, não altura fixa: o tema define fonte e preenchimento vertical, e a altura fixa de
    // 18 px cortava o texto da busca. Assim o campo cresce até o tamanho natural do tema.
    edit_search_->setMinimumHeight(kMinFilterBarHeightPx);
    row->addWidget(edit_search_, 1);

    combo_tag_ = new QComboBox(this);
    combo_tag_->setObjectName(QStringLiteral("brushPaletteTagFilter"));
    combo_tag_->setMinimumHeight(kMinFilterBarHeightPx);
    combo_tag_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo_tag_->setMinimumContentsLength(kTagFilterMinChars);
    combo_tag_->setToolTip(QStringLiteral("Filtrar pelos pincéis que têm esta tag"));
    row->addWidget(combo_tag_);

    layout->addLayout(row);
    // Buscar ou trocar a tag não muda os presets: só refaz as células, sem remontar a lista de tags.
    connect(edit_search_, &QLineEdit::textChanged, this, [this](const QString&) { RebuildGridCells(); });
    connect(combo_tag_, &QComboBox::currentIndexChanged, this, [this](int) { RebuildGridCells(); });
}

void BrushPaletteWidget::RefreshTagList() {
    if (!combo_tag_) {
        return;
    }
    std::vector<QString> tags;
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        for (const std::string& tag : preset.tags) {
            const QString text = QString::fromStdString(tag);
            if (std::find(tags.begin(), tags.end(), text) == tags.end()) {
                tags.push_back(text);
            }
        }
    }
    std::sort(tags.begin(), tags.end(), [](const QString& a, const QString& b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });

    const QString current = combo_tag_->currentData().toString();
    const QSignalBlocker blocker(combo_tag_);
    combo_tag_->clear();
    combo_tag_->addItem(QStringLiteral("Todas as tags"), QString());
    for (const QString& tag : tags) {
        combo_tag_->addItem(tag, tag);
    }
    const int index = combo_tag_->findData(current);
    combo_tag_->setCurrentIndex(index >= 0 ? index : 0);
}

void BrushPaletteWidget::BuildToolGrid() {
    RefreshTagList();
    RebuildGridCells();
}

void BrushPaletteWidget::RebuildGridCells() {
    while (QLayoutItem* item = grid_layout_->takeAt(0)) {
        if (item->widget()) {
            delete item->widget();
        }
        delete item;
    }
    cells_.clear();

    const QString query = edit_search_ ? edit_search_->text() : QString();
    const QString tag = combo_tag_ ? combo_tag_->currentData().toString() : QString();
    const BrushPresetFilter filter = MakeBrushPresetFilter(current_category_, query, tag);

    int row = 0;
    int col = 0;

    for (const auto& item : palette_.Tools()) {
        if (!CategoryShowsTool(item.id)) {
            continue;
        }

        const bool is_sel = IsSelectionTool(item.id);
        const bool is_active = (item.id == active_tool_id_ && active_preset_idx_ < 0);
        QIcon icon = BrushIconFactory::GetIcon(item.id, 14);
        QString short_name = GetToolShortName(item.id);

        auto* cell = new BrushCellWidget(item.id, -1, short_name, icon, is_sel, is_active, grid_container_);
        connect(cell, &BrushCellWidget::cellClicked, this, &BrushPaletteWidget::OnCellClicked);
        connect(cell, &BrushCellWidget::cellContextMenu, this, &BrushPaletteWidget::OnCellContextMenu);

        cells_.push_back(cell);
        grid_layout_->addWidget(cell, row, col);

        ++col;
        if (col >= kPresetGridColumns) {
            col = 0;
            ++row;
        }
    }

    if (current_category_ == ToolCategory::All || IsPresetPlatformCategory(current_category_)) {
        auto& bm = BrushManager::Instance();
        for (size_t i = 0; i < bm.PresetCount(); ++i) {
            const auto* preset = bm.GetPreset(i);
            if (!preset || !PresetMatchesFilter(*preset, filter)) {
                continue;
            }

            const int preset_idx = static_cast<int>(i);
            const bool is_active = (active_preset_idx_ == preset_idx);
            QIcon icon = BrushIconFactory::GetPresetIcon(*preset);
            const QString full_name = QString::fromStdString(preset->name);

            auto* cell = new BrushCellWidget(ToolId::Brush, preset_idx, full_name, icon, false, is_active,
                                             grid_container_, BrushPresetKey(*preset));
            cell->setToolTip(PresetTooltip(*preset));
            connect(cell, &BrushCellWidget::cellClicked, this, &BrushPaletteWidget::OnCellClicked);
            connect(cell, &BrushCellWidget::cellContextMenu, this, &BrushPaletteWidget::OnCellContextMenu);
            connect(cell, &BrushCellWidget::presetDropped, this, &BrushPaletteWidget::OnPresetDropped);

            cells_.push_back(cell);
            grid_layout_->addWidget(cell, row, col);

            ++col;
            if (col >= kPresetGridColumns) {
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

} // namespace Draw
