#include "tool_panel_sections.hpp"
#include "../common/ui_text.hpp"
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <cmath>

namespace Draw {

namespace {

constexpr int kPaintPercentMax = 100;

} // namespace

void ToolPanelSections::FillMixModes(QComboBox* combo) {
    combo->addItem(UiText::tr("Normal"), static_cast<int>(ColorMixMode::Regular));
    combo->addItem(UiText::tr("Perceptual"), static_cast<int>(ColorMixMode::Perceptual));
    combo->addItem(UiText::tr("Pigmento (tinta)"), static_cast<int>(ColorMixMode::Pigment));
}

ToolPanelSections::MixControls ToolPanelSections::BuildMixOptions(
    QWidget* parent, QVBoxLayout* layout,
    std::function<void(ColorMixMode)> on_mix, std::function<void(int)> on_paint) {
    MixControls controls;
    controls.container = new QWidget(parent);
    auto* column = new QVBoxLayout(controls.container);
    column->setContentsMargins(0, 0, 0, 0);

    auto* row = new QHBoxLayout();
    row->addWidget(new QLabel(UiText::tr("Tipo de Mistura:"), controls.container));
    controls.mix = new QComboBox(controls.container);
    FillMixModes(controls.mix);
    row->addWidget(controls.mix, 1);
    column->addLayout(row);
    QObject::connect(controls.mix, QOverload<int>::of(&QComboBox::currentIndexChanged), parent,
                     [combo = controls.mix, on_mix = std::move(on_mix)](int) {
                         on_mix(static_cast<ColorMixMode>(combo->currentData().toInt()));
                     });

    controls.paint_row = new QWidget(controls.container);
    auto* paint_column = new QVBoxLayout(controls.paint_row);
    paint_column->setContentsMargins(0, 0, 0, 0);
    controls.paint = BuildSliderRow(parent, paint_column, UiText::tr("Tinta Própria (%):"), 0, kPaintPercentMax, 0,
                                    controls.paint_value, std::move(on_paint));
    column->addWidget(controls.paint_row);
    layout->addWidget(controls.container);
    return controls;
}

void ToolPanelSections::MixControls::Sync(const BrushParams& params) const {
    const QSignalBlocker block_mix(mix);
    const QSignalBlocker block_paint(paint);
    mix->setCurrentIndex(mix->findData(static_cast<int>(params.mix_mode)));
    const int percent = static_cast<int>(std::lround(params.smudge_paint * kPaintPercentMax));
    paint->setValue(percent);
    paint_value->setText(QString::number(percent));
    paint_row->setVisible(params.mode == BrushPaintMode::Smudge);
    container->setVisible(SupportsColorMix(params.mode));
}

} // namespace Draw
