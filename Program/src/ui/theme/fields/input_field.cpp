#include "input_field.hpp"

namespace Draw::ThemeFields {

namespace {

QString BuildComboAndSpinRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString base_rule = QString(
        "/* ComboBox & SpinBox */\n"
        "QComboBox, QSpinBox, QDoubleSpinBox {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "    font-size: %8px;\n"
        "}\n"
    ).arg(c.surface.panel,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_md_px),
          QString::number(in.combo_pad_v_px),
          QString::number(in.combo_pad_h_px),
          QString::number(ty.base_font_px));

    const QString states_rule = QString(
        "QComboBox:hover, QSpinBox:hover,\n"
        "QDoubleSpinBox:hover {\n"
        "    border-color: %1;\n"
        "}\n"
        "QComboBox:focus, QSpinBox:focus,\n"
        "QDoubleSpinBox:focus {\n"
        "    border-color: %2;\n"
        "}\n"
        "QComboBox::drop-down {\n"
        "    border: none;\n"
        "    width: %3px;\n"
        "}\n"
    ).arg(c.border.focus_soft,
          c.brand.primary,
          QString::number(in.combo_dropdown_w_px));

    const QString popup_rule = QString(
        "QComboBox QAbstractItemView {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    selection-background-color: %3;\n"
        "    border: %4px solid %5;\n"
        "    padding: %6px;\n"
        "}\n\n"
    ).arg(c.surface.elevated,
          c.text.primary,
          c.brand.primary_soft_bg,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(in.combo_popup_pad_px));

    return base_rule + states_rule + popup_rule;
}

QString BuildLineEditRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    return QString(
        "/* Text Inputs */\n"
        "QLineEdit {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "    font-size: %8px;\n"
        "}\n"
        "QLineEdit:focus {\n"
        "    border: %3px solid %9;\n"
        "}\n"
    ).arg(c.surface.panel,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_md_px),
          QString::number(in.line_pad_v_px),
          QString::number(in.line_pad_h_px),
          QString::number(ty.base_font_px),
          c.brand.primary);
}

} // namespace

QString BuildInputStyle(const ThemeSpec& spec) {
    return BuildComboAndSpinRules(spec) + BuildLineEditRules(spec);
}

QString BuildGroupBoxStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;

    return QString(
        "QGroupBox {\n"
        "    font-weight: bold;\n"
        "    border: %1px solid %2;\n"
        "    border-radius: %3px;\n"
        "    margin-top: %4px;\n"
        "    padding-top: %5px;\n"
        "}\n"
        "QGroupBox::title {\n"
        "    subcontrol-origin: margin;\n"
        "    left: %6px;\n"
        "    padding: 0 %7px;\n"
        "}\n"
    ).arg(QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sh.radius_md_px),
          QString::number(in.group_margin_top_px),
          QString::number(in.group_pad_top_px),
          QString::number(in.group_title_left_px),
          QString::number(in.group_title_pad_h_px));
}

} // namespace Draw::ThemeFields
