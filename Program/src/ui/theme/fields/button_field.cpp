#include "button_field.hpp"

namespace Draw::ThemeFields {

QString BuildButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString normal_rule = QString(
        "/* Buttons */\n"
        "QPushButton {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "    font-weight: 400;\n"
        "    font-size: %8px;\n"
        "}\n"
    ).arg(c.surface.control,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(sh.radius_md_px),
          QString::number(b.pad_v_px),
          QString::number(b.pad_h_px),
          QString::number(ty.base_font_px));

    const QString hover_pressed_rule = QString(
        "QPushButton:hover {\n"
        "    background: %1;\n"
        "    border-color: %2;\n"
        "}\n"
        "QPushButton:pressed {\n"
        "    background: %3;\n"
        "}\n"
    ).arg(c.surface.control_hover, c.border.hover, c.surface.elevated);

    const QString checked_disabled_rule = QString(
        "QPushButton:checked {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "}\n"
        "QPushButton:disabled {\n"
        "    background: %5;\n"
        "    color: %6;\n"
        "    border-color: %7;\n"
        "}\n"
    ).arg(c.brand.primary_soft_bg,
          c.brand.primary_soft_text,
          QString::number(sh.border_thin_px),
          c.brand.primary_soft_border,
          c.surface.disabled,
          c.text.disabled,
          c.border.subtle);

    return normal_rule + hover_pressed_rule + checked_disabled_rule;
}

QString BuildPrimaryActionButtonStyle(const ThemeSpec& spec,
                                      int pad_v_px,
                                      int pad_h_px,
                                      int radius_px) {
    const auto& c = spec.colors;
    return QString(
        "QPushButton {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: none;\n"
        "    border-radius: %3px;\n"
        "    padding: %4px %5px;\n"
        "    font-weight: bold;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background-color: %6;\n"
        "}\n"
        "QPushButton:pressed {\n"
        "    background-color: %7;\n"
        "}\n"
    ).arg(c.brand.primary_action,
          c.text.on_accent,
          QString::number(radius_px),
          QString::number(pad_v_px),
          QString::number(pad_h_px),
          c.brand.primary_action_hover,
          c.brand.primary_action_pressed);
}

QString BuildSecondaryActionButtonStyle(const ThemeSpec& spec,
                                        int pad_v_px,
                                        int pad_h_px,
                                        int radius_px) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    return QString(
        "QPushButton {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px %7px;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background-color: %8;\n"
        "}\n"
    ).arg(c.brand.secondary_action,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(radius_px),
          QString::number(pad_v_px),
          QString::number(pad_h_px),
          c.brand.secondary_action_hover);
}

QString BuildSuccessActionButtonStyle(const ThemeSpec& spec,
                                      int pad_v_px,
                                      int pad_h_px,
                                      int radius_px) {
    const auto& c = spec.colors;
    return QString(
        "QPushButton {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    font-weight: bold;\n"
        "    padding: %3px %4px;\n"
        "    border-radius: %5px;\n"
        "    border: none;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background: %6;\n"
        "}\n"
    ).arg(c.semantic.success,
          c.text.on_accent,
          QString::number(pad_v_px),
          QString::number(pad_h_px),
          QString::number(radius_px),
          c.semantic.success_hover);
}

} // namespace Draw::ThemeFields
