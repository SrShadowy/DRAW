#include "tool_panel_sections.hpp"
#include "../common/ui_text.hpp"
#include <QCheckBox>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace Draw {

QCheckBox* ToolPanelSections::BuildStayInAreaOption(QWidget* parent, QVBoxLayout* layout,
                                                    std::function<void(bool)> on_changed) {
    auto* check = new QCheckBox(UiText::tr("Não atravessar as linhas"), parent);
    check->setObjectName("strokeStayInArea");
    check->setToolTip(UiText::tr(
        "A borracha só apaga na área fechada onde o traço começou.\n"
        "As linhas são as das camadas marcadas como Referência; sem nenhuma marcada, apaga normalmente."));
    QObject::connect(check, &QCheckBox::toggled, parent, std::move(on_changed));
    layout->insertWidget(0, check);   // no topo: no fim, sumiria embaixo dos controles deslizantes
    return check;
}

void ToolPanelSections::SyncStayInArea(QCheckBox* check, const BrushParams& params) {
    const QSignalBlocker block(check);
    check->setChecked(params.stay_in_area);
    check->setVisible(params.mode == BrushPaintMode::Eraser);
}

} // namespace Draw
