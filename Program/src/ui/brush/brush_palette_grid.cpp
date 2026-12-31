// F40 — montagem da grade da paleta: ferramentas da sub-ferramenta, presets do mesmo tópico e o
// filtro por nome/tag. Separado de brush_palette_widget.cpp para manter os arquivos no teto.
#include "brush_palette_widget.hpp"
#include "brush_palette_filter.hpp"
#include "brush_icon_factory.hpp"
#include "brush_preset_drag.hpp"
#include "../theme/theme.hpp"
#include "../../brush/brush_manager.hpp"
#include "../common/ui_text.hpp"
#include "brush_display_name.hpp"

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
constexpr int kToolIconPx = 14;
constexpr int kTagFilterMinChars = 8;   // tag longa não alarga o painel inteiro

// F40: dica com o nome inteiro e as tags (o rótulo da célula pode ser cortado pela largura).
QString PresetTooltip(const BrushPreset& preset) {
    QString text = BrushDisplayName(preset);
    if (!preset.tags.empty()) {
        QStringList tags;
        for (const std::string& tag : preset.tags) {
            tags << UiText::FromEngine(tag);
        }
        text += UiText::tr("\nTags: ") + tags.join(", ");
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
    edit_search_->setPlaceholderText(UiText::tr("Buscar pincel ou tag..."));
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
    combo_tag_->setToolTip(UiText::tr("Favoritos, usados recentemente ou os pincéis que têm uma tag"));
    row->addWidget(combo_tag_);

    layout->addLayout(row);
    // Buscar ou trocar a tag não muda os presets: só refaz as células, sem remontar a lista de tags.
    connect(edit_search_, &QLineEdit::textChanged, this, [this](const QString&) { RebuildGridCells(); });
    connect(combo_tag_, &QComboBox::currentIndexChanged, this, [this](int) {
        UpdateHeaderTitle();
        RebuildGridCells();
    });
}

void BrushPaletteWidget::RefreshTagList() {
    if (!combo_tag_) {
        return;
    }
    const QString current = combo_tag_->currentData().toString();
    const List list = ShownList();
    const QSignalBlocker blocker(combo_tag_);
    combo_tag_->clear();
    combo_tag_->addItem(UiText::tr("Todas as tags"), QString());
    AddListItems();
    for (const QString& tag : AllBrushTags()) {
        combo_tag_->addItem(UiText::FromEngine(tag.toStdString()), tag);
    }
    const int index = list != List::Topic ? static_cast<int>(list) : combo_tag_->findData(current);
    combo_tag_->setCurrentIndex(index >= 0 ? index : 0);
}

void BrushPaletteWidget::BuildToolGrid() {
    RefreshTagList();
    RebuildGridCells();
}

namespace {

BrushCellWidget::Content PresetContent(const BrushPreset& preset, int index) {
    BrushCellWidget::Content content;
    content.tool_id = ToolId::Brush;
    content.preset_idx = index;
    content.display_name = BrushDisplayName(preset);
    content.icon = BrushIconFactory::GetPresetIcon(preset);
    content.preset_id = BrushPresetKey(preset);
    content.tooltip = PresetTooltip(preset);
    return content;
}

BrushCellWidget::Content ToolContent(ToolId id) {
    BrushCellWidget::Content content;
    content.tool_id = id;
    content.display_name = BrushPaletteWidget::GetToolShortName(id);
    content.icon = BrushIconFactory::GetIcon(id, kToolIconPx);
    content.is_selection_tool = IsSelectionTool(id);
    return content;
}

void AddMatching(const BrushPresetFilter& filter, std::vector<BrushCellWidget::Content>& contents) {
    const auto& presets = BrushManager::Instance().Presets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (PresetMatchesFilter(presets[i], filter)) {
            contents.push_back(PresetContent(presets[i], static_cast<int>(i)));
        }
    }
}

} // namespace

std::vector<BrushCellWidget::Content> BrushPaletteWidget::GridContents() const {
    std::vector<BrushCellWidget::Content> contents;
    const auto& presets = BrushManager::Instance().Presets();
    const QString query = edit_search_ ? edit_search_->text() : QString();
    if (ShownList() != List::Topic) {
        const BrushPresetFilter filter = MakeBrushPresetFilter(ToolCategory::All, query, QString());
        for (int index : ListedPresets()) {
            const BrushPreset& preset = presets[static_cast<size_t>(index)];
            if (PresetMatchesFilter(preset, filter)) {
                contents.push_back(PresetContent(preset, index));
            }
        }
        return contents;
    }

    contents = TopicTools();
    if (current_category_ != ToolCategory::All && !IsPresetPlatformCategory(current_category_)) {
        return contents;
    }
    const QString tag = combo_tag_ ? combo_tag_->currentData().toString() : QString();
    AddMatching(MakeBrushPresetFilter(current_category_, query, tag), contents);
    return contents;
}

std::vector<BrushCellWidget::Content> BrushPaletteWidget::TopicTools() const {
    std::vector<BrushCellWidget::Content> contents;
    for (const auto& item : palette_.Tools()) {
        if (CategoryShowsTool(item.id)) {
            contents.push_back(ToolContent(item.id));
        }
    }
    return contents;
}

std::vector<BrushCellWidget::Content> BrushPaletteWidget::SiblingTools() const {
    std::vector<BrushCellWidget::Content> contents;
    for (const auto& item : palette_.Tools()) {
        if (GetToolCategory(item.id) == GetToolCategory(active_tool_id_)) {
            contents.push_back(ToolContent(item.id));
        }
    }
    return contents;
}

std::vector<BrushCellWidget::Content> BrushPaletteWidget::TopicBrushes(const QString& query, const QString& tag) const {
    std::vector<BrushCellWidget::Content> contents = TopicTools();
    const ToolCategory topic =
        IsPresetPlatformCategory(current_category_) ? current_category_ : ToolCategory::All;
    AddMatching(MakeBrushPresetFilter(topic, query, tag), contents);
    return contents;
}

std::vector<BrushCellWidget::Content> BrushPaletteWidget::BrushesWithIds(const std::vector<QString>& ids) {
    std::vector<BrushCellWidget::Content> contents;
    for (const int index : PresetsWithIds(ids)) {
        contents.push_back(PresetContent(BrushManager::Instance().Presets()[static_cast<size_t>(index)], index));
    }
    return contents;
}

BrushCellWidget::Content BrushPaletteWidget::ActiveBrush() const {
    const BrushPreset* preset =
        active_preset_idx_ >= 0 ? BrushManager::Instance().GetPreset(static_cast<size_t>(active_preset_idx_)) : nullptr;
    return preset ? PresetContent(*preset, active_preset_idx_) : ToolContent(active_tool_id_);
}

// A posição na grade fica com o mesmo widget; só o conteúdo muda. Recriar todos custava dezenas de
// milissegundos por letra digitada na busca com centenas de pincéis.
void BrushPaletteWidget::RebuildGridCells() {
    const std::vector<BrushCellWidget::Content> contents = GridContents();
    while (cells_.size() < contents.size()) {
        AddGridCell();
    }
    for (size_t i = 0; i < cells_.size(); ++i) {
        const bool used = i < contents.size();
        // Escondida, a célula solta o ícone (e a ponta do pincel) que mostrava.
        cells_[i]->SetContent(used ? contents[i] : BrushCellWidget::Content());
        cells_[i]->setVisible(used);
    }
    shown_cells_ = contents.size();
    UpdateEmptyListText();
    UpdateSelectionStyles();
}

void BrushPaletteWidget::AddGridCell() {
    auto* cell = new BrushCellWidget(grid_container_);
    if (stroke_params_of_) {
        MakeCellShowStroke(*cell);
    }
    connect(cell, &BrushCellWidget::cellClicked, this, &BrushPaletteWidget::OnCellClicked);
    connect(cell, &BrushCellWidget::cellContextMenu, this, &BrushPaletteWidget::OnCellContextMenu);
    connect(cell, &BrushCellWidget::presetHovered, this, &BrushPaletteWidget::OnPresetHovered);
    connect(cell, &BrushCellWidget::presetDropped, this, &BrushPaletteWidget::OnPresetDropped);
    const int position = static_cast<int>(cells_.size());
    grid_layout_->addWidget(cell, position / kPresetGridColumns, position % kPresetGridColumns);
    cells_.push_back(cell);
}

bool BrushPaletteWidget::CategoryShowsTool(ToolId id) const {
    const ToolCategory cat = GetToolCategory(id);
    if (current_category_ == ToolCategory::All) {
        return cat != ToolCategory::Linework;   // "Todas" = ferramentas raster
    }
    return cat == current_category_;
}

void BrushPaletteWidget::UpdateSelectionStyles() {
    for (size_t i = 0; i < shown_cells_; ++i) {
        BrushCellWidget* cell = cells_[i];
        if (active_preset_idx_ >= 0) {
            cell->SetSelected(cell->GetPresetIdx() == active_preset_idx_);
        } else {
            cell->SetSelected(cell->GetToolId() == active_tool_id_ && cell->GetPresetIdx() < 0);
        }
    }
    emit selectionChanged();
}

} // namespace Draw
