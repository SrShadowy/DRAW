#include "tool_panel_sections.hpp"
#include "tool_panel_widget.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace Draw {

ToolPanelSections::BucketControls ToolPanelSections::BuildBucketOptions(
    QWidget* owner,
    QVBoxLayout* parent_layout,
    const std::function<void()>& on_changed) {
    const auto& panel_m = Theme::Active().metrics.panel;
    BucketControls controls;
    controls.container = new QWidget(owner);
    auto* layout = new QVBoxLayout(controls.container);
    layout->setContentsMargins(
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px,
        panel_m.size_preset_spacing_px,
        panel_m.panel_margin_px);
    layout->setSpacing(panel_m.panel_spacing_px + 1);

    controls.title = new QLabel(UiText::tr("Propriedades [Balde]"), controls.container);
    LiveTheme::Style(*controls.title, []() { return ThemeProject::ToolPanelTheme::MoveTitleStyle(); });
    layout->addWidget(controls.title);

    const BucketSettings defaults;
    controls.gesture_row = new QWidget(controls.container);
    auto* gesture_layout = new QHBoxLayout(controls.gesture_row);
    gesture_layout->setContentsMargins(0, 0, 0, 0);
    gesture_layout->addWidget(new QLabel(UiText::tr("Modo:"), controls.gesture_row));
    controls.gesture = new QComboBox(controls.gesture_row);
    controls.gesture->addItem(UiText::tr("Clique"), static_cast<int>(BucketGesture::Click));
    controls.gesture->addItem(UiText::tr("Arrastar (várias áreas)"), static_cast<int>(BucketGesture::Drag));
    controls.gesture->addItem(UiText::tr("Laço (áreas fechadas dentro)"), static_cast<int>(BucketGesture::Lasso));
    controls.gesture->addItem(UiText::tr("Forma à mão (preenche o laço)"), static_cast<int>(BucketGesture::Shape));
    controls.gesture->setToolTip(UiText::tr("Arrastar: cada área tocada é preenchida. Laço: preenche as áreas que\n"
                                 "cabem inteiras no laço. Forma à mão: o contorno desenhado sai preenchido,\n"
                                 "com borda suave. Um Ctrl+Z desfaz o gesto todo."));
    gesture_layout->addWidget(controls.gesture, 1);
    layout->addWidget(controls.gesture_row);
    QObject::connect(controls.gesture, QOverload<int>::of(&QComboBox::currentIndexChanged), owner,
                     [on_changed](int) { on_changed(); });

    // Laço: forma quase fechada conta como fechada (usa o "Fechar vãos" de baixo).
    controls.lasso_close_gaps = new QCheckBox(UiText::tr("Fechar formas abertas"), controls.container);
    controls.lasso_close_gaps->setToolTip(
        UiText::tr("Só no modo Laço. Uma forma com uma abertura menor que \"Fechar vãos\" conta como fechada\n"
        "e é pintada junto. Ligar com \"Fechar vãos\" em 0 sugere um valor."));
    controls.lasso_close_gaps->setChecked(defaults.lasso_close_gaps);
    layout->addWidget(controls.lasso_close_gaps);

    // Opções de detecção: a forma à mão (F63) não detecta nada, então elas somem nesse modo.
    controls.detect_box = new QWidget(controls.container);
    QWidget* const detect = controls.detect_box;
    auto* detect_layout = new QVBoxLayout(detect);
    detect_layout->setContentsMargins(0, 0, 0, 0);
    detect_layout->setSpacing(layout->spacing());
    layout->addWidget(detect);

    auto* source_row = new QHBoxLayout();
    source_row->addWidget(new QLabel(UiText::tr("Detectar em:"), detect));
    controls.source = new QComboBox(detect);
    controls.source->addItem(UiText::tr("Camada atual"), static_cast<int>(BucketSource::CurrentLayer));
    controls.source->addItem(UiText::tr("Todas as visíveis"), static_cast<int>(BucketSource::AllVisible));
    controls.source->addItem(UiText::tr("Camadas de referência"), static_cast<int>(BucketSource::ReferenceLayers));
    controls.source->setToolTip(UiText::tr("De onde o balde lê a área a pintar. Ele sempre pinta só na camada atual.\n"
                                "Referência: marque a camada da linha em \"Referência\" no painel de camadas."));
    source_row->addWidget(controls.source, 1);
    detect_layout->addLayout(source_row);
    QObject::connect(controls.source, QOverload<int>::of(&QComboBox::currentIndexChanged), owner,
                     [on_changed](int) { on_changed(); });

    controls.tolerance = BuildSliderRow(
        detect, detect_layout, UiText::tr("Tolerância:"), 0, kMaxBucketTolerance, defaults.tolerance,
        controls.tolerance_value, [on_changed](int) { on_changed(); });
    controls.expand = BuildSliderRow(
        detect, detect_layout, UiText::tr("Expandir / contrair (px):"), -kMaxBucketExpandPx, kMaxBucketExpandPx,
        defaults.expand_px, controls.expand_value, [on_changed](int) { on_changed(); });
    controls.gap = BuildSliderRow(
        detect, detect_layout, UiText::tr("Fechar vãos (px):"), 0, kMaxBucketGapPx, defaults.gap_close_px,
        controls.gap_value, [on_changed](int) { on_changed(); });
    controls.gap->setToolTip(UiText::tr("Aberturas na linha até este tamanho não deixam a tinta vazar (0 = desligado)"));
    QSlider* const gap_slider = controls.gap;
    QObject::connect(controls.lasso_close_gaps, &QCheckBox::toggled, owner, [gap_slider, on_changed](bool on) {
        if (on && gap_slider->value() == 0) {
            gap_slider->setValue(kDefaultLassoGapPx);   // já avisa pelo próprio slider
            return;
        }
        on_changed();
    });
    controls.antialias = new QCheckBox(UiText::tr("Borda suave"), detect);
    controls.antialias->setChecked(defaults.antialias);
    detect_layout->addWidget(controls.antialias);
    QObject::connect(controls.antialias, &QCheckBox::toggled, owner, [on_changed](bool) { on_changed(); });

    auto* lbl_hint = new QLabel(UiText::tr("Expandir passa por baixo da linha; contrair afasta dela."), detect);
    lbl_hint->setWordWrap(true);
    LiveTheme::Style(*lbl_hint, []() { return ThemeProject::ToolPanelTheme::MoveDescriptionStyle(); });
    detect_layout->addWidget(lbl_hint);

    parent_layout->addWidget(controls.container);
    return controls;
}

void ToolPanelSections::BucketControls::Sync(const BucketSettings& settings) const {
    const QSignalBlocker block_tolerance(tolerance);
    const QSignalBlocker block_expand(expand);
    const QSignalBlocker block_antialias(antialias);
    const QSignalBlocker block_source(source);
    const QSignalBlocker block_gap(gap);
    const QSignalBlocker block_gesture(gesture);
    const QSignalBlocker block_lasso_gaps(lasso_close_gaps);
    lasso_close_gaps->setChecked(settings.lasso_close_gaps);
    gesture->setCurrentIndex(gesture->findData(static_cast<int>(settings.gesture)));
    gap->setValue(settings.gap_close_px);
    gap_value->setText(QString::number(settings.gap_close_px));
    source->setCurrentIndex(source->findData(static_cast<int>(settings.source)));
    tolerance->setValue(settings.tolerance);
    tolerance_value->setText(QString::number(settings.tolerance));
    expand->setValue(settings.expand_px);
    expand_value->setText(QString::number(settings.expand_px));
    antialias->setChecked(settings.antialias);
    ShowDetectOptions(settings.gesture);
}

void ToolPanelSections::BucketControls::ShowDetectOptions(BucketGesture mode) const {
    // A varinha esconde a linha do modo e sempre detecta.
    const bool bucket = gesture_row->isVisibleTo(container);
    detect_box->setVisible(!(bucket && mode == BucketGesture::Shape));
    lasso_close_gaps->setVisible(bucket && mode == BucketGesture::Lasso);
}

BucketSettings ToolPanelSections::BucketControls::Read() const {
    BucketSettings settings;
    settings.tolerance = tolerance->value();
    settings.expand_px = expand->value();
    settings.antialias = antialias->isChecked();
    settings.source = static_cast<BucketSource>(source->currentData().toInt());
    settings.gap_close_px = gap->value();
    settings.gesture = static_cast<BucketGesture>(gesture->currentData().toInt());
    settings.lasso_close_gaps = lasso_close_gaps->isChecked();
    return settings;
}

void ToolPanelWidget::SetBucketOptions(const BucketSettings& options) {
    bucket_options_ = options;
    if (!bucket_section_for_wand_) {
        bucket_controls_.Sync(options);
        emit toolOptionsSynced();
    }
}

void ToolPanelWidget::SetWandOptions(const BucketSettings& options) {
    wand_options_ = options;
    if (bucket_section_for_wand_) {
        bucket_controls_.Sync(options);
        emit toolOptionsSynced();
    }
}

void ToolPanelWidget::ShowBucketSectionFor(ToolId id, bool is_preset) {
    if (!bucket_controls_.container) {
        return;
    }
    const bool is_bucket = (!is_preset && id == ToolId::Bucket);
    const bool is_wand = (!is_preset && id == ToolId::SelectWand);
    bucket_controls_.container->setVisible(is_bucket || is_wand);
    if (!is_bucket && !is_wand) {
        return;
    }
    // A seleção do DRAW é binária: borda suave não vale para a varinha.
    bucket_section_for_wand_ = is_wand;
    bucket_controls_.title->setText(is_wand ? UiText::tr("Propriedades [Varinha]") : UiText::tr("Propriedades [Balde]"));
    bucket_controls_.source->setToolTip(
        is_wand ? UiText::tr("De onde a varinha lê a área a selecionar. A seleção vale para o documento inteiro;\n"
                  "só a pintura fica na camada ativa. Referência: marque a camada da linha em\n"
                  "\"Referência\" no painel de camadas.")
                : UiText::tr("De onde o balde lê a área a pintar. Ele sempre pinta só na camada atual.\n"
                  "Referência: marque a camada da linha em \"Referência\" no painel de camadas."));
    bucket_controls_.antialias->setVisible(!is_wand);
    bucket_controls_.gesture_row->setVisible(!is_wand);
    bucket_controls_.Sync(is_wand ? wand_options_ : bucket_options_);
}

void ToolPanelWidget::OnBucketControlsChanged() {
    const BucketSettings options = bucket_controls_.Read();
    bucket_controls_.tolerance_value->setText(QString::number(options.tolerance));
    bucket_controls_.expand_value->setText(QString::number(options.expand_px));
    bucket_controls_.gap_value->setText(QString::number(options.gap_close_px));
    bucket_controls_.ShowDetectOptions(options.gesture);
    if (bucket_section_for_wand_) {
        wand_options_ = options;
        emit wandOptionsChanged(options);
    } else {
        bucket_options_ = options;
        emit bucketOptionsChanged(options);
    }
}

} // namespace Draw
