#pragma once

#include <QWidget>
#include <QPushButton>
#include <QGridLayout>
#include <QScrollArea>
#include <QLabel>
#include <functional>
#include <utility>
#include <optional>
#include <vector>
#include <QTimer>
#include "../tool_panels/tool_palette.hpp"
#include "brush_cell_widget.hpp"
#include "brush_selection_source.hpp"
#include "../../brush/brush_preset.hpp"
#include "../../core/effects/gradient_ramp.hpp"
#include "../../io/user_settings_recent_io.hpp"
#include "../../io/palette_library.hpp"

class QComboBox;
class QMenu;
class QLineEdit;
class QVBoxLayout;

namespace Draw {

class BrushStrokeThumbnail;
class ShortcutRegistry;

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
    [[nodiscard]] static QString GetToolShortName(ToolId id);   // brush_palette_names.cpp

    void SelectTool(ToolId id);
    void SelectPreset(int preset_idx);
    bool SelectPresetById(const std::string& preset_id);
    // F34f: abre o editor deste preset (menu do atalho da barra e menu da paleta).
    bool EditPresetById(const std::string& preset_id);
    // F34f: atalhos vigentes do programa (editor e importação recusam conflito com eles).
    void SetShortcutRegistry(const ShortcutRegistry& registry) noexcept { shortcut_registry_ = &registry; }
    void SetCategoryFilter(ToolCategory cat);
    void RefreshPresets();
    // F34a: soltar um preset sobre um botão da faixa muda a sub-ferramenta dele.
    void MovePresetToCategory(const QString& preset_id, ToolCategory cat);
    // F40: a grade atual mostra este preset (sub-ferramenta + busca/tag)? Usado pelos testes.
    [[nodiscard]] bool IsPresetVisible(int preset_idx) const noexcept {
        for (size_t i = 0; i < shown_cells_; ++i) {
            if (cells_[i]->GetPresetIdx() == preset_idx) {
                return true;
            }
        }
        return false;
    }
    // Para quem escolhe pincel fora do painel (ui/interface/brush_picker, brush_chip e brush_strip).
    // `TopicBrushes`: as ferramentas e os pincéis do tópico; se o tópico não pinta, todos os pincéis.
    [[nodiscard]] std::vector<BrushCellWidget::Content> TopicBrushes(const QString& query, const QString& tag) const;
    [[nodiscard]] static std::vector<BrushCellWidget::Content> BrushesWithIds(const std::vector<QString>& ids);
    [[nodiscard]] BrushCellWidget::Content ActiveBrush() const;
    // As ferramentas da mesma família da que está em uso (retângulo, laço, varinha...), na ordem do painel.
    [[nodiscard]] std::vector<BrushCellWidget::Content> SiblingTools() const;
    void ChooseBrush(ToolId id, int preset_idx) { OnCellClicked(id, preset_idx); }
    // F21d: "Da seleção" no editor de pincel.
    void SetSelectionSource(BrushSelectionSource source) { selection_source_ = std::move(source); }
    // F55: os degradês da pessoa vão no pacote exportado; os de um pacote importado entram na lista dela
    // (`add` devolve quantos eram novos).
    using OwnGradients = std::function<std::vector<GradientPreset>()>;
    using AddGradients = std::function<int(const std::vector<GradientPreset>&)>;
    void SetGradientExchange(OwnGradients own, AddGradients add) {
        own_gradients_ = std::move(own);
        add_gradients_ = std::move(add);
    }
    // F40f: paletas nomeadas da pessoa no pacote .drawassets (todos) e na importação.
    using OwnPalettes = std::function<std::vector<PaletteAsset>()>;
    using AddPalettes = std::function<int(const std::vector<PaletteAsset>&)>;
    void SetPaletteExchange(OwnPalettes own, AddPalettes add) {
        own_palettes_ = std::move(own);
        add_palettes_ = std::move(add);
    }
    // Com a lista num painel próprio, a grade de pincéis estica com o painel (a altura do tema
    // vira o mínimo); sem isso, fica na altura fixa do tema.
    void SetGridStretch(bool stretch);

    // F40b: além dos pincéis da sub-ferramenta, a grade mostra duas listas de qualquer sub-ferramenta:
    // os favoritos (os atalhos da barra da esquerda, na ordem dela) e os usados por último.
    enum class List { Topic, Favorites, Recent };
    using FavoriteIdsSource = std::function<std::vector<QString>()>;
    void SetFavoriteIdsSource(FavoriteIdsSource source) { favorite_ids_of_ = std::move(source); }
    void OnFavoritesChanged();
    void SetRecentPresets(const RecentFilesData& recent) { recent_presets_ = recent; }
    [[nodiscard]] List ShownList() const;

    // F40c: prévia embaixo da grade. Mostra o pincel em uso, com os ajustes dos sliders, ou o que está
    // sob o ponteiro (`params_of` diz com que parâmetros ele seria usado se fosse escolhido).
    using PresetParamsSource = std::function<BrushParams(const BrushPreset&)>;
    void SetPresetParamsSource(PresetParamsSource params_of) { params_of_ = std::move(params_of); }
    void SetPreviewParams(const BrushParams& params);
    void SetPreviewAvailable(bool available);   // a ferramenta ativa pinta?
    void SetPreviewShown(bool shown);           // a escolha do usuário
    [[nodiscard]] bool IsPreviewShown() const noexcept { return preview_shown_; }

    // Interfaces por zonas (brush_palette_strokes.cpp): cada célula mostra o traço do pincel. `params_of`
    // diz com que ajustes ele viria se fosse escolhido; nada = a ferramenta não deixa traço.
    using StrokeParamsSource = std::function<std::optional<BrushParams>(const BrushCellWidget::Content&)>;
    void UseStrokeLook(StrokeParamsSource params_of);
    void LeaveStrokeLook();   // de volta à grade de ícones

signals:
    void previewShownChanged(bool shown);
    void presetUsed(const QString& preset_id);   // F40b: escolhido; entra nos recentes
    void favoriteToggled(const QString& preset_id, bool favorite);
    void toolSelected(ToolId id);
    void brushPresetSelected(const BrushPreset& preset);
    void brushPresetModified(const BrushPreset& preset);
    // F34c: pincel criado, importado, duplicado ou apagado (os atalhos favoritos se atualizam).
    void presetsChanged();
    void selectionChanged();   // outro pincel ou outra ferramenta em uso

private slots:
    void OnCellClicked(ToolId id, int preset_idx);
    void OnCreateBrushClicked();
    void OnImportBrushesClicked();
    void OnImportAssetsPackClicked();   // F40f
    void OnCellContextMenu(const QPoint& pos, ToolId id, int preset_idx);
    void OnPresetDropped(const QString& preset_id, int target_idx, bool insert_before);

private:
    // F34f: editor de um preset existente (menu da paleta e do atalho da barra).
    void OpenPresetEditor(int preset_idx);
    void DeletePreset(int preset_idx);   // pergunta antes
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
    std::vector<BrushCellWidget*> cells_;   // uma por posição; as que sobram ficam escondidas
    size_t shown_cells_ = 0;
    BrushSelectionSource selection_source_;   // F21d
    OwnGradients own_gradients_;              // F55
    AddGradients add_gradients_;
    OwnPalettes own_palettes_;                // F40f
    AddPalettes add_palettes_;
    const ShortcutRegistry* shortcut_registry_ = nullptr;

    FavoriteIdsSource favorite_ids_of_;
    RecentFilesData recent_presets_;
    QLabel* lbl_empty_list_ = nullptr;

    void SetupLists(QVBoxLayout* layout);           // brush_palette_lists.cpp
    void AddListItems();
    [[nodiscard]] std::vector<int> ListedPresets() const;
    [[nodiscard]] static std::vector<int> PresetsWithIds(const std::vector<QString>& ids);
    void LeaveList();                               // volta aos pincéis da sub-ferramenta
    void AddFavoriteAction(QMenu& menu, const BrushPreset& preset);
    // brush_palette_restore.cpp: só aparece no pincel de fábrica que o usuário alterou.
    void AddRestoreBuiltinAction(QMenu& menu, int preset_idx);
    void RestoreBuiltinPreset(int preset_idx);
    void AddRestoreRemovedAction(QMenu& menu);   // só com algum de fábrica excluído
    void ShowChangedPreset(int preset_idx, ToolCategory old_topic);
    void UpdateEmptyListText();
    void NotePresetUsed(const BrushPreset& preset);

    BrushStrokeThumbnail* preview_ = nullptr;
    BrushParams preview_params_;
    PresetParamsSource params_of_;
    int hovered_preset_ = -1;
    bool preview_shown_ = true;
    bool preview_available_ = false;

    StrokeParamsSource stroke_params_of_;   // vazio: a grade de sempre, com ícones
    QObject* stroke_look_ = nullptr;        // dono das ligações do visual de traço: vão embora com ele
    QTimer stroke_wait_;                    // junta os pedidos (deslizante, rolagem, largura)
    QTimer stroke_drawer_;                  // um traço por volta do laço: a gaveta abre na hora
    void StyleIconGrid();
    void MakeCellShowStroke(BrushCellWidget& cell);
    void AskActiveStroke();
    void StartDrawingStrokes();
    void DropHiddenStrokes();
    void DrawNextStroke();

    void SetupPreview(QVBoxLayout* layout);         // brush_palette_preview.cpp
    void OnPresetHovered(int preset_idx);
    void UpdatePreview();
    void SetupUI();
    void SetupFilterBar(QVBoxLayout* layout);       // brush_palette_grid.cpp
    void RefreshTagList();                          // brush_palette_grid.cpp
    void BuildToolGrid();                           // brush_palette_grid.cpp
    void RebuildGridCells();                        // brush_palette_grid.cpp
    [[nodiscard]] std::vector<BrushCellWidget::Content> GridContents() const;
    [[nodiscard]] std::vector<BrushCellWidget::Content> TopicTools() const;
    void AddGridCell();
    void UpdateSelectionStyles();
    void UpdateHeaderTitle();
    [[nodiscard]] bool CategoryShowsTool(ToolId id) const;
    static QString GetCategoryTitle(ToolCategory cat);
};

} // namespace Draw
