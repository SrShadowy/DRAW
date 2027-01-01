#pragma once

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include "../../brush/brush_params.hpp"
#include "../../core/linework/linework_editing.hpp"
#include "../../core/liquify/liquify_brush.hpp"
#include "../../core/liquify/liquify_targets.hpp"
#include "../../io/user_settings_bucket_io.hpp"
#include "../../tools/shape_tool.hpp"
#include "../../tools/stroke_guide.hpp"
#include "../../tools/stroke_symmetry.hpp"
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>

namespace Draw {

inline constexpr int kLineworkWeightSliderMin = 1;
inline constexpr int kLineworkWeightSliderMax = 100;
inline constexpr int kLineworkDefaultWeightSliderPx = 4;

// F22: botões da sessão de liquify.
enum class LiquifyCommand { Apply, Cancel, RestoreAll };

class ToolPanelSections {
public:
    static QComboBox* BuildStabilizerRow(
        QWidget* owner,
        QBoxLayout* parent_layout,
        int default_index,
        const std::function<void(int)>& on_changed);

    // Tipo de mistura e, no dedo, tinta própria (tool_panel_mix.cpp).
    struct MixControls {
        QWidget* container = nullptr;
        QComboBox* mix = nullptr;
        QSlider* paint = nullptr;
        QWidget* paint_row = nullptr;
        QLineEdit* paint_value = nullptr;
        void Sync(const BrushParams& params) const;
    };
    static void FillMixModes(QComboBox* combo);
    static MixControls BuildMixOptions(
        QWidget* parent, QVBoxLayout* layout,
        std::function<void(ColorMixMode)> on_mix, std::function<void(int)> on_paint);

    // F65: o traço para nas linhas das camadas de referência (tool_panel_stroke_area.cpp).
    // O vão só aparece com a opção ligada.
    struct StrokeAreaControls {
        QWidget* container = nullptr;
        QCheckBox* stay = nullptr;
        QWidget* gap_row = nullptr;
        QSlider* gap = nullptr;
        QLineEdit* gap_value = nullptr;
        void Sync(const BrushParams& params) const;
    };
    static StrokeAreaControls BuildStrokeAreaOptions(
        QWidget* parent, QVBoxLayout* layout,
        std::function<void(bool)> on_stay, std::function<void(int)> on_gap);

    // `val_label` é a caixa do valor (F47): mostra o número e aceita digitar outro. Sem `on_typed`,
    // o número digitado é o valor do slider (arredondado e limitado à faixa dele). Com `on_typed`,
    // quem chama interpreta o texto (o tamanho do pincel é em px, não na escala do slider) e
    // devolve false se não for um valor válido.
    static QSlider* BuildSliderRow(
        QWidget* owner,
        QBoxLayout* parent_layout,
        const QString& title,
        int min_v,
        int max_v,
        int cur_v,
        QLineEdit*& val_label,
        const std::function<void(int)>& on_changed,
        QWidget** container_out = nullptr,
        std::function<bool(const QString&)> on_typed = {});

    static void BuildSizePresets(
        QWidget* owner,
        QBoxLayout* parent_layout,
        const std::function<void(double)>& on_size_clicked);

    static QWidget* BuildMoveOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        const std::function<void(int, int)>& on_nudge);

    // Opções das ferramentas Linework (tool_panel_linework_options.cpp): espessura base (px) dos traços
    // novos e da ferramenta Weight; o que a borracha apaga e o tamanho dela.
    static QWidget* BuildLineworkOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        int initial_weight_px,
        const std::function<void(int)>& on_weight_changed,
        const std::function<void(const LineworkEraserSettings&)>& on_eraser_changed);

    // Os controles de dentro dessa seção que uma barra pode repetir.
    struct LineworkControls {
        QSlider* weight = nullptr;
        QLineEdit* weight_value = nullptr;
        QComboBox* eraser_mode = nullptr;
    };

    // F23b — opções do balde (tool_panel_bucket.cpp). Read() devolve o que está na tela; Sync() mostra
    // `settings` sem disparar `on_changed`.
    struct BucketControls {
        QWidget* container = nullptr;
        QLabel* title = nullptr;   // "[Balde]" ou "[Varinha]" (F23f)
        QSlider* tolerance = nullptr;
        QLineEdit* tolerance_value = nullptr;
        QSlider* expand = nullptr;
        QLineEdit* expand_value = nullptr;
        QCheckBox* antialias = nullptr;
        QComboBox* source = nullptr;   // F23c: onde detectar a região
        QComboBox* gesture = nullptr;  // F23e: clique, arrastar ou laço (só o balde)
        QWidget* gesture_row = nullptr;
        QWidget* detect_box = nullptr; // origem, tolerância, expandir, vãos e borda suave
        QCheckBox* lasso_close_gaps = nullptr;   // laço: "Fechar formas abertas"
        QSlider* gap = nullptr;        // F23d: fechar vãos (px)
        QLineEdit* gap_value = nullptr;
        void Sync(const BucketSettings& settings) const;
        // F63: a forma à mão não detecta, então esconde as opções de detecção; "Fechar formas
        // abertas" só aparece no laço.
        void ShowDetectOptions(BucketGesture mode) const;
        [[nodiscard]] BucketSettings Read() const;
    };
    static BucketControls BuildBucketOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        const std::function<void()>& on_changed);

    // F41c/F41d — tipo da guia do traço (tool_panel_guide.cpp). O dado de cada item é o GuideKind.
    // F41e — na mesma seção, o modo da simetria (dado = SymmetryMode), os traços do radial e as
    // linhas e o ângulo do espelho livre.
    struct GuideControls {
        QWidget* container = nullptr;
        QComboBox* kind = nullptr;
        QPushButton* remove_ruler = nullptr;
        QPushButton* remove_all_rulers = nullptr;
        QComboBox* symmetry = nullptr;
        QSpinBox* radial_count = nullptr;
        QWidget* radial_row = nullptr;   // só com a simetria radial
        QSpinBox* line_count = nullptr;
        QDoubleSpinBox* axis_angle = nullptr;   // graus, de 0 a 180 (é uma linha, não uma seta)
        QWidget* free_row = nullptr;     // só com o espelho livre
        QPushButton* add_line = nullptr;
        QPushButton* remove_line = nullptr;
        QWidget* loose_row = nullptr;    // só com as linhas soltas
        // O que está na tela (o centro não é do painel).
        [[nodiscard]] SymmetrySettings ReadSymmetry() const;
        // Mostra `settings` sem disparar sinais.
        void SyncSymmetry(const SymmetrySettings& settings) const;
    };
    static GuideControls BuildGuideOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        const std::function<void(GuideKind)>& on_changed,
        const std::function<void(bool all)>& on_remove_rulers,
        const std::function<void(const SymmetrySettings&)>& on_symmetry_changed,
        const std::function<void(bool add)>& on_loose_line);

    // F22 — opções do liquify (tool_panel_liquify.cpp). O dado de cada modo é o LiquifyMode; os
    // sliders são em %. O tamanho não está aqui: é o do pincel.
    struct LiquifyControls {
        QWidget* container = nullptr;
        QComboBox* mode = nullptr;
        QComboBox* targets = nullptr;   // dado = LiquifyTargets
        QSlider* strength = nullptr;
        QLineEdit* strength_value = nullptr;
        QSlider* hardness = nullptr;
        QLineEdit* hardness_value = nullptr;
        QSlider* distortion = nullptr;
        QLineEdit* distortion_value = nullptr;
        QSlider* momentum = nullptr;
        QLineEdit* momentum_value = nullptr;
        QCheckBox* pressure = nullptr;
        QSlider* adjust = nullptr;      // intensidade do que a sessão já deformou
        QLineEdit* adjust_value = nullptr;
        QPushButton* apply = nullptr;
        QPushButton* cancel = nullptr;
        QPushButton* restore = nullptr;
        // O que está na tela (sem o tamanho).
        [[nodiscard]] LiquifyBrush Read() const;
        // Mostra o estado do ajuste vindo do canvas, sem avisar de volta.
        void ShowAdjust(bool available, double amount) const;
    };
    static LiquifyControls BuildLiquifyOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        const std::function<void()>& on_changed,
        const std::function<void(LiquifyTargets)>& on_targets,
        const std::function<void(double)>& on_adjust,
        const std::function<void(LiquifyCommand)>& on_command);

    // F54 — opções das formas (tool_panel_shape.cpp). O dado de cada item é o ShapeKind ou ShapePaint.
    struct ShapeControls {
        QWidget* container = nullptr;
        QComboBox* kind = nullptr;
        QComboBox* paint = nullptr;
        QWidget* paint_row = nullptr;   // a linha não tem dentro
        QCheckBox* from_center = nullptr;
        QLabel* brush = nullptr;        // com qual pincel a forma sai
        QWidget* points_row = nullptr;   // só polígono e estrela
        QSpinBox* points = nullptr;
        [[nodiscard]] ShapeSettings Read() const;
    };
    static ShapeControls BuildShapeOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        const std::function<void()>& on_changed);

    // Exibição da seleção: transparente (só contorno, estilo SAI) ou colorida (contorno + preenchimento)
    static QWidget* BuildSelectionOptions(
        QWidget* owner,
        QVBoxLayout* parent_layout,
        bool initial_filled,
        const std::function<void(bool)>& on_fill_changed,
        const std::function<void(bool)>& on_morph);
};

} // namespace Draw
