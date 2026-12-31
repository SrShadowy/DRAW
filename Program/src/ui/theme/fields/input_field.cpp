#include "input_field.hpp"
#include "../live_theme.hpp"
#include "../theme_storage.hpp"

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

// As setas de listas e campos de número. O Soft Graphite fica como sempre foi, sem elas.
QString BuildArrowRules(const ThemeSpec& spec) {
    if (SameTheme(spec, ThemePresets::SoftGraphite())) {
        return {};
    }
    constexpr int kArrowPx = 12;
    constexpr int kStepWidthPx = 20;
    return QString(
        "QComboBox::down-arrow { image: url(:/icons/arrow-down.png); width: %1px; height: %1px; }\n"
        "QSpinBox::up-button, QDoubleSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::down-button {\n"
        "    subcontrol-origin: border; width: %2px; border: none; background: transparent; margin: 1px;\n"
        "}\n"
        "QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-position: top right; }\n"
        "QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-position: bottom right; }\n"
        "QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,\n"
        "QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover { background: %3; border-radius: %4px; }\n"
        "QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {\n"
        "    image: url(:/icons/arrow-up.png); width: %1px; height: %1px;\n"
        "}\n"
        "QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {\n"
        "    image: url(:/icons/arrow-down.png); width: %1px; height: %1px;\n"
        "}\n"
    ).arg(QString::number(kArrowPx), QString::number(kStepWidthPx), spec.colors.surface.control_hover,
          QString::number(spec.metrics.shape.radius_sm_px));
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

QString BuildCheckBoxStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    constexpr int kIndicatorPx = 14;
    constexpr int kSpacingPx = 6;
    // A marca é branca: no tema claro a caixa marcada leva a cor cheia, ou a marca some.
    const QString& checked_fill = LiveTheme::IsLight(spec) ? c.brand.primary_action : c.brand.primary_soft_bg;
    // A marca é PNG de propósito: imagem SVG em folha de estilo depende de um plugin do Qt que o pacote
    // do Windows não leva. Os PNGs (1x, 2x e 3x de kIndicatorPx) saem de resources/icons/check.svg.
    return QString(
        "/* CheckBox */\n"
        "QCheckBox {\n"
        "    background: transparent;\n"
        "    spacing: %1px;\n"
        "}\n"
        "QCheckBox::indicator {\n"
        "    width: %2px;\n"
        "    height: %2px;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    background-color: %6;\n"
        "}\n"
        "QCheckBox::indicator:hover {\n"
        "    background-color: %7;\n"
        "    border-color: %8;\n"
        "}\n"
        "QCheckBox::indicator:checked {\n"
        "    background-color: %9;\n"
        "    border-color: %10;\n"
        "    image: url(:/icons/check.png);\n"
        "}\n"
        "QCheckBox::indicator:disabled {\n"
        "    background-color: %11;\n"
        "    border-color: %12;\n"
        "}\n"
        "QCheckBox::indicator:checked:disabled {\n"
        "    background-color: %11;\n"
        "    border-color: %12;\n"
        "}\n"
    ).arg(QString::number(kSpacingPx),
          QString::number(kIndicatorPx),
          QString::number(sh.border_thin_px),
          c.border.control,
          QString::number(sh.radius_sm_px),
          c.surface.control,
          c.surface.control_hover,
          c.border.hover,
          checked_fill,
          c.brand.primary_soft_border,
          c.surface.disabled,
          c.border.subtle);
}

// A bolinha: sem regra própria ela some no tema escuro. A marcada é um anel grosso da cor da marca.
QString BuildRadioButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    constexpr int kSizePx = 14;
    constexpr int kThinPx = 1;
    constexpr int kThickPx = 5;
    return QString(
        "QRadioButton::indicator { width: %1px; height: %1px; border: %2px solid %3; border-radius: %4px; background: %5; }\n"
        "QRadioButton::indicator:checked { width: %6px; height: %6px; border: %7px solid %8; background: %9; }\n"
    ).arg(QString::number(kSizePx - 2 * kThinPx), QString::number(kThinPx), c.text.secondary,
          QString::number(kSizePx / 2), c.surface.deep, QString::number(kSizePx - 2 * kThickPx),
          QString::number(kThickPx), c.brand.primary_action, c.text.on_accent);
}

QString BuildInputStyle(const ThemeSpec& spec) {
    return BuildComboAndSpinRules(spec) + BuildArrowRules(spec) + BuildLineEditRules(spec) + BuildCheckBoxStyle(spec) +
           BuildRadioButtonStyle(spec);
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
