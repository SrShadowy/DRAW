#include "tool_panel_sections.hpp"
#include "tool_panel_widget.hpp"
#include "../theme/theme.hpp"
#include "../theme/project/tool_panel_theme.hpp"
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

    controls.title = new QLabel("Propriedades [Balde]", controls.container);
    controls.title->setStyleSheet(ThemeProject::ToolPanelTheme::MoveTitleStyle());
    layout->addWidget(controls.title);

    const BucketSettings defaults;
    controls.gesture_row = new QWidget(controls.container);
    auto* gesture_layout = new QHBoxLayout(controls.gesture_row);
    gesture_layout->setContentsMargins(0, 0, 0, 0);
    gesture_layout->addWidget(new QLabel("Modo:", controls.gesture_row));
    controls.gesture = new QComboBox(controls.gesture_row);
    controls.gesture->addItem("Clique", static_cast<int>(BucketGesture::Click));
    controls.gesture->addItem("Arrastar (várias áreas)", static_cast<int>(BucketGesture::Drag));
    controls.gesture->addItem("Laço (áreas fechadas dentro)", static_cast<int>(BucketGesture::Lasso));
    controls.gesture->setToolTip("Arrastar: cada área tocada é preenchida. Laço: preenche as áreas que\n"
                                 "cabem inteiras no laço. Um Ctrl+Z desfaz o gesto todo.");
    gesture_layout->addWidget(controls.gesture, 1);
    layout->addWidget(controls.gesture_row);
    QObject::connect(controls.gesture, QOverload<int>::of(&QComboBox::currentIndexChanged), owner,
                     [on_changed](int) { on_changed(); });

    auto* source_row = new QHBoxLayout();
    source_row->addWidget(new QLabel("Detectar em:", controls.container));
    controls.source = new QComboBox(controls.container);
    controls.source->addItem("Camada atual", static_cast<int>(BucketSource::CurrentLayer));
    controls.source->addItem("Todas as visíveis", static_cast<int>(BucketSource::AllVisible));
    controls.source->addItem("Camadas de referência", static_cast<int>(BucketSource::ReferenceLayers));
    controls.source->setToolTip("De onde o balde lê a área a pintar. Ele sempre pinta só na camada atual.\n"
                                "Referência: marque a camada da linha em \"Referência\" no painel de camadas.");
    source_row->addWidget(controls.source, 1);
    layout->addLayout(source_row);
    QObject::connect(controls.source, QOverload<int>::of(&QComboBox::currentIndexChanged), owner,
                     [on_changed](int) { on_changed(); });

    controls.tolerance = BuildSliderRow(
        controls.container, layout, "Tolerância:", 0, kMaxBucketTolerance, defaults.tolerance,
        controls.tolerance_value, [on_changed](int) { on_changed(); });
    controls.expand = BuildSliderRow(
        controls.container, layout, "Expandir / contrair (px):", -kMaxBucketExpandPx, kMaxBucketExpandPx,
        defaults.expand_px, controls.expand_value, [on_changed](int) { on_changed(); });
    controls.gap = BuildSliderRow(
        controls.container, layout, "Fechar vãos (px):", 0, kMaxBucketGapPx, defaults.gap_close_px,
        controls.gap_value, [on_changed](int) { on_changed(); });
    controls.gap->setToolTip("Aberturas na linha até este tamanho não deixam a tinta vazar (0 = desligado)");
    controls.antialias = new QCheckBox("Borda suave", controls.container);
    controls.antialias->setChecked(defaults.antialias);
    layout->addWidget(controls.antialias);
    QObject::connect(controls.antialias, &QCheckBox::toggled, owner, [on_changed](bool) { on_changed(); });

    auto* lbl_hint = new QLabel("Expandir passa por baixo da linha; contrair afasta dela.", controls.container);
    lbl_hint->setWordWrap(true);
    lbl_hint->setStyleSheet(ThemeProject::ToolPanelTheme::MoveDescriptionStyle());
    layout->addWidget(lbl_hint);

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
    gesture->setCurrentIndex(gesture->findData(static_cast<int>(settings.gesture)));
    gap->setValue(settings.gap_close_px);
    gap_value->setText(QString::number(settings.gap_close_px));
    source->setCurrentIndex(source->findData(static_cast<int>(settings.source)));
    tolerance->setValue(settings.tolerance);
    tolerance_value->setText(QString::number(settings.tolerance));
    expand->setValue(settings.expand_px);
    expand_value->setText(QString::number(settings.expand_px));
    antialias->setChecked(settings.antialias);
}

BucketSettings ToolPanelSections::BucketControls::Read() const {
    BucketSettings settings;
    settings.tolerance = tolerance->value();
    settings.expand_px = expand->value();
    settings.antialias = antialias->isChecked();
    settings.source = static_cast<BucketSource>(source->currentData().toInt());
    settings.gap_close_px = gap->value();
    settings.gesture = static_cast<BucketGesture>(gesture->currentData().toInt());
    return settings;
}

void ToolPanelWidget::SetBucketOptions(const BucketSettings& options) {
    bucket_options_ = options;
    if (!bucket_section_for_wand_) {
        bucket_controls_.Sync(options);
    }
}

void ToolPanelWidget::SetWandOptions(const BucketSettings& options) {
    wand_options_ = options;
    if (bucket_section_for_wand_) {
        bucket_controls_.Sync(options);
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
    bucket_controls_.title->setText(is_wand ? "Propriedades [Varinha]" : "Propriedades [Balde]");
    bucket_controls_.source->setToolTip(
        is_wand ? "De onde a varinha lê a área a selecionar. A seleção vale para o documento inteiro;\n"
                  "só a pintura fica na camada ativa. Referência: marque a camada da linha em\n"
                  "\"Referência\" no painel de camadas."
                : "De onde o balde lê a área a pintar. Ele sempre pinta só na camada atual.\n"
                  "Referência: marque a camada da linha em \"Referência\" no painel de camadas.");
    bucket_controls_.antialias->setVisible(!is_wand);
    bucket_controls_.gesture_row->setVisible(!is_wand);
    bucket_controls_.Sync(is_wand ? wand_options_ : bucket_options_);
}

void ToolPanelWidget::OnBucketControlsChanged() {
    const BucketSettings options = bucket_controls_.Read();
    bucket_controls_.tolerance_value->setText(QString::number(options.tolerance));
    bucket_controls_.expand_value->setText(QString::number(options.expand_px));
    bucket_controls_.gap_value->setText(QString::number(options.gap_close_px));
    if (bucket_section_for_wand_) {
        wand_options_ = options;
        emit wandOptionsChanged(options);
    } else {
        bucket_options_ = options;
        emit bucketOptionsChanged(options);
    }
}

} // namespace Draw
