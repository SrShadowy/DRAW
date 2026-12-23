#include "filter_modal_theme.hpp"
#include "../fields/button_field.hpp"
#include "../fields/input_field.hpp"
#include "../fields/slider_field.hpp"

namespace Draw::ThemeProject::FilterModalTheme {

QString BuildDialogStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& b = spec.metrics.button;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString dialog_rule = QString(
        "QDialog {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    font-size: %3px;\n"
        "}\n"
    ).arg(c.surface.modal,
          c.text.primary,
          QString::number(ty.base_font_px));

    const QString group_rule = ThemeFields::BuildGroupBoxStyle(spec);
    const QString checkbox_rule = ThemeFields::BuildCheckBoxStyle(spec);
    const QString slider_rule = ThemeFields::BuildFilterSliderStyle(spec);

    const QString spin_rule = QString(
        "QSpinBox, QDoubleSpinBox {\n"
        "    background-color: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "    color: %5;\n"
        "    padding: %6px;\n"
        "}\n"
    ).arg(c.surface.deep,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_sm_px),
          c.text.primary,
          QString::number(in.combo_popup_pad_px));

    const QString ok_button_rule = ThemeFields::BuildPrimaryActionButtonStyle(
        spec, b.filter_pad_v_px, b.filter_pad_h_px, sh.radius_md_px);

    const QString cancel_button_rule = QString(
        "QPushButton#cancelBtn {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "}\n"
        "QPushButton#cancelBtn:hover {\n"
        "    background-color: %5;\n"
        "}\n"
    ).arg(c.brand.secondary_action,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.control,
          c.brand.secondary_action_hover);

    return dialog_rule + group_rule + checkbox_rule + slider_rule + spin_rule + ok_button_rule +
           cancel_button_rule;
}

void Apply(QDialog* dialog, const ThemeSpec& spec) {
    if (dialog) {
        dialog->setStyleSheet(BuildDialogStyle(spec));
    }
}

} // namespace Draw::ThemeProject::FilterModalTheme
