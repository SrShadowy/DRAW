#pragma once

#include <QWidget>
#include <QPushButton>
#include <QGridLayout>
#include <QScrollArea>
#include <QLabel>
#include <utility>
#include <vector>
#include "../tool_panels/tool_palette.hpp"
#include "brush_cell_widget.hpp"
#include "brush_selection_source.hpp"
#include "../../brush/brush_preset.hpp"

namespace Draw {

class BrushPaletteWidget : public QWidget {
    Q_OBJECT

public:
    explicit BrushPaletteWidget(QWidget* parent = nullptr);
    ~BrushPaletteWidget() override = default;

    [[nodiscard]] ToolId ActiveToolId() const noexcept {
        return active_tool_id_;
    }
    [[nodiscard]] int ActivePresetIdx() const noexcept {
        return active_preset_idx_;
    }
    [[nodiscard]] ToolCategory CurrentCategory() const noexcept {
        return current_category_;
    }
    [[nodiscard]] std::string ActivePresetId() const;

    void SelectTool(ToolId id);
    void SelectPreset(int preset_idx);
    bool SelectPresetById(const std::string& preset_id);
    void SetCategoryFilter(ToolCategory cat);
    void RefreshPresets();
    // F21d: "Da seleção" no editor de pincel.
    void SetSelectionSource(BrushSelectionSource source) { selection_source_ = std::move(source); }

signals:
    void toolSelected(ToolId id);
    void brushPresetSelected(const BrushPreset& preset);
    void brushPresetModified(const BrushPreset& preset);

private slots:
    void OnCellClicked(ToolId id, int preset_idx);
    void OnCreateBrushClicked();
    void OnImportBrushesClicked();
    void OnCellContextMenu(const QPoint& pos, ToolId id, int preset_idx);

private:
    ToolPalette palette_;
    ToolId active_tool_id_ = ToolId::Pen;
    ToolCategory current_category_ = ToolCategory::Pen;
    int active_preset_idx_ = -1;

    QLabel* lbl_title_ = nullptr;
    QPushButton* btn_create_brush_ = nullptr;
    QPushButton* btn_import_brushes_ = nullptr;
    QScrollArea* scroll_area_ = nullptr;
    QWidget* grid_container_ = nullptr;
    QGridLayout* grid_layout_ = nullptr;
    std::vector<BrushCellWidget*> cells_;
    BrushSelectionSource selection_source_;   // F21d

    void SetupUI();
    void BuildToolGrid();
    void UpdateSelectionStyles();
    void UpdateHeaderTitle();
    [[nodiscard]] bool CategoryShowsTool(ToolId id) const;
    static QString GetToolShortName(ToolId id);     // brush_palette_names.cpp
    static QString GetCategoryTitle(ToolCategory cat);
};

} // namespace Draw
