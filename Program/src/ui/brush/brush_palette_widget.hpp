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

class QComboBox;
class QLineEdit;
class QVBoxLayout;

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
    // F34f: abre o editor deste preset (menu do atalho da barra e menu da paleta).
    bool EditPresetById(const std::string& preset_id);
    void SetCategoryFilter(ToolCategory cat);
    void RefreshPresets();
    // F34a: soltar um preset sobre um botão da faixa muda a sub-ferramenta dele.
    void MovePresetToCategory(const QString& preset_id, ToolCategory cat);
    // F40: a grade atual mostra este preset (sub-ferramenta + busca/tag)? Usado pelos testes.
    [[nodiscard]] bool IsPresetVisible(int preset_idx) const noexcept {
        for (const auto* cell : cells_) {
            if (cell && cell->GetPresetIdx() == preset_idx) {
                return true;
            }
        }
        return false;
    }
    // F21d: "Da seleção" no editor de pincel.
    void SetSelectionSource(BrushSelectionSource source) { selection_source_ = std::move(source); }
    // Com a lista num painel próprio, a grade de pincéis estica com o painel (a altura do tema
    // vira o mínimo); sem isso, fica na altura fixa do tema.
    void SetGridStretch(bool stretch);

signals:
    void toolSelected(ToolId id);
    void brushPresetSelected(const BrushPreset& preset);
    void brushPresetModified(const BrushPreset& preset);
    // F34c: pincel criado, importado, duplicado ou apagado (os atalhos favoritos se atualizam).
    void presetsChanged();

private slots:
    void OnCellClicked(ToolId id, int preset_idx);
    void OnCreateBrushClicked();
    void OnImportBrushesClicked();
    void OnCellContextMenu(const QPoint& pos, ToolId id, int preset_idx);
    void OnPresetDropped(const QString& preset_id, int target_idx, bool insert_before);

private:
    // F34f: editor de um preset existente (menu da paleta e do atalho da barra).
    void OpenPresetEditor(int preset_idx);
    ToolPalette palette_;
    ToolId active_tool_id_ = ToolId::Pen;
    ToolCategory current_category_ = ToolCategory::Pen;
    int active_preset_idx_ = -1;

    QLabel* lbl_title_ = nullptr;
    QPushButton* btn_create_brush_ = nullptr;
    QPushButton* btn_import_brushes_ = nullptr;
    QLineEdit* edit_search_ = nullptr;   // F40: busca por nome/tag
    QComboBox* combo_tag_ = nullptr;     // F40: filtro por tag
    QScrollArea* scroll_area_ = nullptr;
    QWidget* grid_container_ = nullptr;
    QGridLayout* grid_layout_ = nullptr;
    std::vector<BrushCellWidget*> cells_;
    BrushSelectionSource selection_source_;   // F21d

    void SetupUI();
    void SetupFilterBar(QVBoxLayout* layout);       // brush_palette_grid.cpp
    void RefreshTagList();                          // brush_palette_grid.cpp
    void BuildToolGrid();                           // brush_palette_grid.cpp
    void RebuildGridCells();                        // brush_palette_grid.cpp
    void UpdateSelectionStyles();
    void UpdateHeaderTitle();
    [[nodiscard]] bool CategoryShowsTool(ToolId id) const;
    static QString GetToolShortName(ToolId id);     // brush_palette_names.cpp
    static QString GetCategoryTitle(ToolCategory cat);
};

} // namespace Draw
