#include "about_modal_theme.hpp"
#include "../fields/button_field.hpp"

namespace Draw::ThemeProject::AboutModalTheme {

QString BuildDialogStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& b = spec.metrics.button;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    const QString dialog_base = QString(
        "QDialog {\n"
        "    background-color: %1;\n"
        "    color: %2;\n"
        "    font-family: %3;\n"
        "}\n"
        "QLabel {\n"
        "    color: %4;\n"
        "}\n"
    ).arg(c.surface.modal,
          c.text.primary,
          ty.ui_font_family,
          c.text.secondary);

    const QString button_rule = ThemeFields::BuildPrimaryActionButtonStyle(
        spec, b.modal_pad_v_px, b.modal_pad_h_px, sh.radius_md_px);

    const QString button_font = QString(
        "QPushButton {\n"
        "    font-size: %1px;\n"
        "}\n"
    ).arg(QString::number(ty.base_font_px));

    return dialog_base + button_rule + button_font;
}

void Apply(QDialog* dialog, const ThemeSpec& spec) {
    if (dialog) {
        dialog->setStyleSheet(BuildDialogStyle(spec));
    }
}

QString TitleLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; font-weight: bold; color: %2;")
        .arg(QString::number(ty.title_font_px), c.semantic.accent_info);
}

QString HeroNameLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; font-weight: bold; color: %2;")
        .arg(QString::number(ty.hero_font_px), c.semantic.accent_info);
}

QString SubtitleLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; font-weight: bold; color: %2;")
        .arg(QString::number(ty.subtitle_font_px), c.brand.secondary_text);
}

QString VersionLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; color: %2; font-weight: 500;")
        .arg(QString::number(ty.base_font_px), c.text.muted);
}

QString BodyLabelStyle(const ThemeSpec& spec) {
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; line-height: %2;")
        .arg(QString::number(ty.base_font_px),
             QString::number(ty.body_line_height));
}

QString BioLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; line-height: %2; color: %3;")
        .arg(QString::number(ty.base_font_px),
             QString::number(ty.body_line_height),
             c.text.secondary);
}

QString CreditsLabelStyle(const ThemeSpec& spec) {
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; line-height: %2;")
        .arg(QString::number(ty.base_font_px),
             QString::number(ty.compact_line_height));
}

QString PreviewFrameStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    return QString(
        "QLabel {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "}"
    ).arg(c.surface.deep,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_lg_px));
}

QString NavButtonStyle(const ThemeSpec& spec) {
    const auto& b = spec.metrics.button;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; padding: %2px %3px;")
        .arg(QString::number(ty.small_font_px),
             QString::number(b.compact_pad_v_px),
             QString::number(b.compact_pad_h_px));
}

} // namespace Draw::ThemeProject::AboutModalTheme
