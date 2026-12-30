#include "tool_panel_sections.hpp"
#include "../common/ui_text.hpp"
#include <QCheckBox>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace Draw {

ToolPanelSections::StrokeAreaControls ToolPanelSections::BuildStrokeAreaOptions(
    QWidget* parent, QVBoxLayout* layout, std::function<void(bool)> on_stay, std::function<void(int)> on_gap) {
    StrokeAreaControls controls;
    controls.container = new QWidget(parent);
    auto* column = new QVBoxLayout(controls.container);
    column->setContentsMargins(0, 0, 0, 0);

    controls.stay = new QCheckBox(UiText::tr("Não atravessar as linhas"), controls.container);
    controls.stay->setObjectName("strokeStayInArea");
    controls.stay->setToolTip(UiText::tr(
        "O traço só muda a folha na área fechada onde começou.\n"
        "As linhas são as das camadas marcadas como Referência; sem nenhuma marcada, o traço sai normalmente."));
    QObject::connect(controls.stay, &QCheckBox::toggled, parent, std::move(on_stay));
    column->addWidget(controls.stay);

    controls.gap = BuildSliderRow(parent, column, UiText::tr("Fechar vãos (px):"), 0, kMaxAreaGapPx, 0,
                                  controls.gap_value, std::move(on_gap), &controls.gap_row);
    controls.gap->setObjectName("strokeAreaGap");
    controls.gap->setToolTip(
        UiText::tr("Aberturas na linha até este tamanho não deixam o traço passar (0 = desligado)"));

    layout->insertWidget(0, controls.container);   // no topo: no fim, sumiria embaixo dos controles deslizantes
    return controls;
}

void ToolPanelSections::StrokeAreaControls::Sync(const BrushParams& params) const {
    const QSignalBlocker block_stay(stay);
    const QSignalBlocker block_gap(gap);
    stay->setChecked(params.stay_in_area);
    gap->setValue(params.area_gap_px);
    gap_value->setText(QString::number(params.area_gap_px));
    gap_row->setVisible(params.stay_in_area);
}

} // namespace Draw
