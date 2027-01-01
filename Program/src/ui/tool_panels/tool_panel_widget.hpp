#pragma once

#include <QWidget>
#include <QComboBox>
#include "tool_panel_sections.hpp"
#include <QSlider>
#include <QLabel>
#include <QPushButton>
#include <array>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>
#include "../../brush/brush_params.hpp"
#include "../../brush/brush_param_catalog.hpp"
#include "../../core/layers/layer.hpp"
#include "../brush/brush_palette_widget.hpp"
#include "../brush/brush_selection_source.hpp"
#include "../color/gradient_editor.hpp"
#include "tool_strip_widget.hpp"
#include <utility>

class QCheckBox;
class QSpacerItem;
class QVBoxLayout;

namespace Draw {

class BrushStateStore;
class ToolPanelPage;

// Partes do pincel que podem virar painéis próprios da janela (tool_panel_parts.cpp).
enum class ToolPanelPart : uint8_t { Stabilizer, Basic, More };
inline constexpr std::size_t kToolPanelPartCount = 3;

class ToolPanelWidget : public QWidget {
    Q_OBJECT

public:
    explicit ToolPanelWidget(QWidget* parent = nullptr);
    ~ToolPanelWidget() override = default;

    [[nodiscard]] const BrushParams& CurrentParams() const noexcept {
        return params_;
    }
    [[nodiscard]] ToolId CurrentToolId() const noexcept {
        return brush_palette_->ActiveToolId();
    }
    [[nodiscard]] ToolCategory ActiveCategory() const noexcept {
        return brush_palette_ ? brush_palette_->CurrentCategory() : ToolCategory::Pen;
    }
    [[nodiscard]] std::string ActivePresetId() const {
        return active_preset_id_;
    }
    [[nodiscard]] ToolStripWidget* GetToolStrip() const noexcept {
        return tool_strip_;
    }
    // Tira a parte do painel e devolve a área (com rolagem) que vai num QDockWidget. A lista de
    // pincéis passa a ocupar o espaço que sobra no painel (tool_panel_parts.cpp).
    [[nodiscard]] QWidget* DetachPart(ToolPanelPart part);
    // Tira a coluna de ícones do painel (vai para uma barra de ferramentas da janela).
    [[nodiscard]] ToolStripWidget* DetachToolStrip();
    [[nodiscard]] ToolPanelPage* Page(ToolPanelPart part) const noexcept {
        return pages_[static_cast<std::size_t>(part)];
    }

    // Controles que as interfaces por zonas (ui/interface/) repetem numa barra.
    [[nodiscard]] QSlider* SizeSlider() const noexcept { return slider_size_; }
    [[nodiscard]] QLineEdit* SizeValue() const noexcept { return label_size_val_; }
    [[nodiscard]] QSlider* DensitySlider() const noexcept { return slider_density_; }
    [[nodiscard]] QLineEdit* DensityValue() const noexcept { return label_density_val_; }
    [[nodiscard]] QSlider* MinSizeSlider() const noexcept { return slider_min_size_; }
    [[nodiscard]] QLineEdit* MinSizeValue() const noexcept { return label_min_size_val_; }
    [[nodiscard]] QSlider* HardnessSlider() const noexcept { return slider_hardness_; }
    [[nodiscard]] QLineEdit* HardnessValue() const noexcept { return label_hardness_val_; }
    [[nodiscard]] QComboBox* StabilizerCombo() const noexcept { return combo_stabilizer_; }
    [[nodiscard]] BrushPaletteWidget& BrushPalette() const noexcept { return *brush_palette_; }
    // Com que ajustes este pincel viria se fosse escolhido agora. Nada: a ferramenta não deixa traço.
    [[nodiscard]] std::optional<BrushParams> StrokeParamsOf(const BrushCellWidget::Content& brush) const;

    // Interfaces por zonas (tool_panel_clean.cpp): pincéis pelo traço e tamanhos prontos no Básico.
    void UseCleanLook();
    void LeaveCleanLook();   // volta a ser o da janela encaixada
    void AddStabilizerPhrase();

    void SetBrushStateStore(BrushStateStore* store);
    bool RestoreSelection(ToolId id, const std::string& preset_id);
    void SelectTool(ToolId id);
    void ToggleEraser();
    [[nodiscard]] bool IsErasing() const noexcept {
        return CurrentToolId() == ToolId::Eraser || CurrentToolId() == ToolId::LineworkEraser;
    }
    // A ferramenta para onde ToggleEraser() volta quando a borracha está ativa.
    [[nodiscard]] ToolId ToolBeforeEraser() const noexcept {
        return vector_mode_ ? linework_tool_before_eraser_ : last_drawing_tool_id_;
    }
    void SetStabilizerLevel(int level);
    void SetBrushParams(const BrushParams& params);
    void SetRecentPresets(const RecentFilesData& recent) { brush_palette_->SetRecentPresets(recent); }   // F40b
    void SetBrushShortcutRegistry(const ShortcutRegistry& registry) { brush_palette_->SetShortcutRegistry(registry); }   // F34f
    void SetPaletteExchange(BrushPaletteWidget::OwnPalettes own, BrushPaletteWidget::AddPalettes add) {
        brush_palette_->SetPaletteExchange(std::move(own), std::move(add));   // F40f
    }
    void SetBrushPreviewShown(bool shown) { brush_palette_->SetPreviewShown(shown); }   // F40c
    void SetColors(Color32 primary, Color32 secondary, bool transparent = false);
    // Camada ativa mudou de tipo: Linework troca a paleta para as ferramentas vetoriais e volta
    // para a ferramenta raster anterior ao sair (tool_panel_linework_mode.cpp).
    void SetLayerMode(LayerType type);
    // F23b: mostra as opções do balde salvas, sem emitir bucketOptionsChanged (tool_panel_bucket.cpp).
    void SetBucketOptions(const BucketSettings& options);
    // A borracha de Linework salva, sem emitir lineworkEraserChanged (tool_panel_linework_options.cpp).
    void SetLineworkEraser(const LineworkEraserSettings& eraser);
    // F23f: idem para a varinha (a mesma seção, com os valores dela).
    void SetWandOptions(const BucketSettings& options);
    // F41c/F41d: mostra o tipo da guia sem emitir guideKindChanged (tool_panel_guide.cpp).
    void SetGuideKind(GuideKind kind);
    [[nodiscard]] const ToolPanelSections::GuideControls& GuideOptions() const noexcept { return guide_controls_; }
    [[nodiscard]] QComboBox* GuideKindCombo() const noexcept { return guide_controls_.kind; }
    // F41e: idem para a simetria.
    void SetSymmetry(const SymmetrySettings& settings);
    [[nodiscard]] QComboBox* SymmetryCombo() const noexcept { return guide_controls_.symmetry; }
    [[nodiscard]] QSpinBox* RadialCountSpin() const noexcept { return guide_controls_.radial_count; }
    [[nodiscard]] QSpinBox* FreeLineCountSpin() const noexcept { return guide_controls_.line_count; }
    [[nodiscard]] QDoubleSpinBox* AxisAngleSpin() const noexcept { return guide_controls_.axis_angle; }
    // F22: o canvas avisa se dá para ajustar a intensidade da sessão de liquify, e em quanto está.
    void ShowLiquifyAdjust(bool available, double amount);
    // F22: a seção do liquify (testes e fiação).
    [[nodiscard]] const ToolPanelSections::LiquifyControls& LiquifyOptions() const noexcept {
        return liquify_controls_;
    }
    [[nodiscard]] const ToolPanelSections::ShapeControls& ShapeOptions() const noexcept { return shape_controls_; }
    [[nodiscard]] const ToolPanelSections::BucketControls& BucketOptions() const noexcept { return bucket_controls_; }
    [[nodiscard]] ToolPanelSections::LineworkControls LineworkOptions() const;   // tool_panel_linework_options.cpp
    [[nodiscard]] GradientEditor* GradientOptions() const noexcept { return gradient_editor_; }   // F55
    [[nodiscard]] bool IsVectorMode() const noexcept { return vector_mode_; }
    // F21c: esconde no painel os controles listados no pincel ativo (lista vazia = todos aparecem).
    void ApplyToolPanelVisibility(const std::vector<BrushParamId>& hidden);
    // Linhas que não fazem sentido para uma ferramenta fixa. Caneta e borracha de seleção só usam
    // o tamanho; nas demais ferramentas, nenhuma linha é escondida.
    [[nodiscard]] std::vector<BrushParamId> HiddenRowsOfFixedTool(ToolId id) const;
    [[nodiscard]] bool IsToolPanelRowVisible(BrushParamId pid) const;   // testes
    // F21d: "Da seleção" no editor de pincel.
    void SetSelectionSource(BrushSelectionSource source);

    static double SliderToBrushSize(int val);
    static int BrushSizeToSlider(double sz);

signals:
    void paramsChanged(const BrushParams& params);
    void stabilizerChanged(int level);
    void brushPreviewShownChanged(bool shown);
    void presetUsed(const QString& preset_id);
    void toolChanged(ToolId id);
    void toolOptionsSynced();   // o programa mudou opções da ferramenta sem passar pelos controles
    void swapColorsRequested();
    void transparentToggled();
    void primaryColorClicked();
    void moveNudgeRequested(int dx, int dy);
    void selectionFillChanged(bool filled);
    // "Expandir…"/"Encolher…" nas Propriedades [Seleção]; true = expandir.
    void selectionMorphRequested(bool expand);
    void lineworkWeightChanged(int weight_px);
    void lineworkEraserChanged(const LineworkEraserSettings& eraser);
    void bucketOptionsChanged(const BucketSettings& options);   // F23b
    void wandOptionsChanged(const BucketSettings& options);     // F23f
    void guideKindChanged(GuideKind kind);                      // F41c/F41d
    void rulerRemovalRequested(bool all);                       // F41g: a escolhida, ou todas
    void symmetryChanged(const SymmetrySettings& settings);     // F41e
    void looseLineRequested(bool add);                          // F41g: nova linha de espelho, ou excluir a escolhida
    void liquifyBrushChanged(const LiquifyBrush& brush);        // F22
    void liquifyCommandRequested(LiquifyCommand command);       // F22
    void liquifyTargetsChanged(LiquifyTargets targets);         // F22
    void liquifyAdjustRequested(double amount);                 // F22: 0 a 1
    void shapeSettingsChanged(const ShapeSettings& settings);   // F54

private slots:
    void OnToolSelected(ToolId id);
    void OnPresetSelected(const BrushPreset& preset);
    void OnPresetModified(const BrushPreset& preset);
    // F34c: um atalho favorito escolhe a sub-ferramenta e o pincel de uma vez.
    void OnFavoriteSelected(const QString& preset_id);
    void OnSizePresetClicked(double size);
    void OnSizeChanged(int value);
    // F47: tamanho digitado na caixa, em px. false = o texto não é um número.
    bool OnSizeTyped(const QString& text);
    void OnStabilizerChanged(int index);

private:
    // Último item escolhido em cada categoria (ferramenta ou preset). Atalhos como B/P e os
    // botões da faixa voltam a esse item em vez de resetar para a ferramenta padrão.
    struct CategorySelection {
        ToolId tool = ToolId::Pen;
        int preset_idx = -1;
        bool valid = false;
    };
    static constexpr std::size_t kCategoryMemorySlots =
        static_cast<std::size_t>(ToolCategory::Shape) + 1;
    void SelectToolExact(ToolId id);   // tool_panel_selection_memory.cpp
    // F40: `category` All = a categoria da ferramenta; preset usa a categoria do próprio tópico.
    void RememberCategorySelection(ToolId id, int preset_idx, ToolCategory category = ToolCategory::All);
    bool TryRestoreCategorySelection(ToolId id);

    ToolPalette palette_;
    BrushParams params_;
    std::array<CategorySelection, kCategoryMemorySlots> category_selection_{};
    ToolId last_drawing_tool_id_ = ToolId::Pen;
    int last_drawing_preset_idx_ = -1;
    std::string active_preset_id_;
    BrushStateStore* state_store_ = nullptr;
    std::unordered_set<uint64_t> loaded_keys_;
    bool is_syncing_ui_ = false;

    ToolStripWidget* tool_strip_ = nullptr;
    BrushPaletteWidget* brush_palette_ = nullptr;
    std::array<ToolPanelPage*, kToolPanelPartCount> pages_{};
    QWidget* brush_basic_box_ = nullptr;   // controles do pincel dentro do Básico (junto das opções)
    QVBoxLayout* content_layout_ = nullptr;
    QSpacerItem* trailing_stretch_ = nullptr;   // some quando a lista de pincéis passa a esticar
    QWidget* move_controls_container_ = nullptr;
    QWidget* selection_controls_container_ = nullptr;
    ToolPanelSections::BucketControls bucket_controls_;
    BucketSettings bucket_options_;
    BucketSettings wand_options_ = DefaultWandSettings();
    bool bucket_section_for_wand_ = false;
    void OnBucketControlsChanged();                         // tool_panel_bucket.cpp
    void ShowBucketSectionFor(ToolId id, bool is_preset);   // tool_panel_bucket.cpp
    QWidget* linework_controls_container_ = nullptr;
    ToolPanelSections::GuideControls guide_controls_;       // F41c/F41d
    ToolPanelSections::LiquifyControls liquify_controls_;   // F22
    ToolPanelSections::ShapeControls shape_controls_;       // F54
    GradientEditor* gradient_editor_ = nullptr;             // F55
    // F54: o pincel das formas, o último escolhido que não é borracha (tool_panel_shape.cpp).
    struct ShapeBrush {
        ToolId tool = ToolId::Pen;
        std::string preset_id;   // vazio = a própria ferramenta
    };
    ShapeBrush shape_brush_;
    void RememberShapeBrush(ToolId tool, const std::string& preset_id);
    // Põe esse pincel nos parâmetros do painel e devolve as linhas que ele esconde.
    std::vector<BrushParamId> LoadShapeBrush();

    bool vector_mode_ = false;
    ToolId last_linework_tool_ = ToolId::LineworkPen;
    ToolId linework_tool_before_eraser_ = ToolId::LineworkPen;
    ToolId raster_tool_before_vector_ = ToolId::Pen;
    std::string raster_preset_before_vector_;
    void ToggleLineworkEraser();
    QComboBox* combo_stabilizer_ = nullptr;
    ToolPanelSections::MixControls mix_controls_;
    ToolPanelSections::StrokeAreaControls stroke_area_controls_;   // F65
    // F21c: linha (QWidget) de cada controle do painel, para esconder por pincel.
    std::vector<std::pair<BrushParamId, QWidget*>> tool_panel_rows_;

    QSlider* slider_size_ = nullptr;
    QSlider* slider_min_size_ = nullptr;
    QSlider* slider_density_ = nullptr;
    QSlider* slider_min_density_ = nullptr;
    QSlider* slider_hardness_ = nullptr;
    QSlider* slider_spacing_ = nullptr;
    QSlider* slider_angle_ = nullptr;
    QSlider* slider_blend_ = nullptr;
    QSlider* slider_dilution_ = nullptr;
    QSlider* slider_persistence_ = nullptr;

    QLineEdit* label_size_val_ = nullptr;
    QLineEdit* label_min_size_val_ = nullptr;
    QLineEdit* label_density_val_ = nullptr;
    QLineEdit* label_min_density_val_ = nullptr;
    QLineEdit* label_hardness_val_ = nullptr;
    QLineEdit* label_spacing_val_ = nullptr;
    QLineEdit* label_angle_val_ = nullptr;
    QLineEdit* label_blend_val_ = nullptr;
    QLineEdit* label_dilution_val_ = nullptr;
    QLineEdit* label_persistence_val_ = nullptr;

    void SetupUI();
    void SetupBrushControls(QVBoxLayout* main_layout);
    void SetupBrushSliders(QVBoxLayout* basic_layout, QVBoxLayout* more_layout);
    void ApplyScaledParam(double BrushParams::* field, QLineEdit* label, int value, double scale);
    void SyncAllSlidersToParams();
    void UpdateContainerVisibility(ToolId id, bool is_preset);
    void PersistActiveParams();
};

} // namespace Draw
