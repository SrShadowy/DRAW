#include "brush_settings_modal_theme.hpp"
#include "../fields/button_field.hpp"

namespace Draw::ThemeProject::BrushSettingsModalTheme {

QString BuildDialogStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;

    return QString(
        "QDialog {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    font-size: %3px;\n"
        "}\n"
    ).arg(c.surface.modal,
          c.text.primary,
          QString::number(ty.base_font_px));
}

void Apply(QDialog* dialog, const ThemeSpec& spec) {
    if (dialog) {
        dialog->setStyleSheet(BuildDialogStyle(spec));
    }
}

QString TipPreviewStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    return QString(
        "border: %1px solid %2;\n"
        "background: %3;\n"
        "border-radius: %4px;"
    ).arg(QString::number(sh.border_thin_px),
          c.border.standard,
          c.surface.panel,
          QString::number(sh.radius_md_px));
}

QString TipInfoLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("color: %1; font-size: %2px;")
        .arg(c.text.muted, QString::number(ty.small_font_px));
}

QString ImportButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    return ThemeFields::BuildPrimaryActionButtonStyle(
        spec, b.compact_pad_v_px, b.pad_h_px, sh.radius_sm_px);
}

QString ResetTipButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    return ThemeFields::BuildSecondaryActionButtonStyle(
        spec, b.compact_pad_v_px, b.pad_h_px, sh.radius_sm_px);
}

QString ClearTestButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;
    return ThemeFields::BuildSecondaryActionButtonStyle(
        spec, in.combo_pad_v_px, b.compact_pad_h_px, sh.radius_sm_px);
}

QString OkButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    return ThemeFields::BuildSuccessActionButtonStyle(
        spec, b.modal_pad_v_px, b.modal_pad_h_px, sh.radius_md_px);
}

QString CancelButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    return ThemeFields::BuildSecondaryActionButtonStyle(
        spec, b.modal_pad_v_px, b.modal_pad_h_px, sh.radius_md_px);
}

} // namespace Draw::ThemeProject::BrushSettingsModalTheme
