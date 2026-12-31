#include "welcome_theme.hpp"

namespace Draw::ThemeProject::WelcomeTheme {

namespace {

constexpr int kTitlePx = 26;
constexpr int kTextPx = 14;
constexpr int kCardBorderPx = 2;
constexpr int kCardPadPx = 8;
constexpr int kDotPx = 8;
constexpr int kButtonPadVPx = 9;
constexpr int kButtonPadHPx = 22;
constexpr int kStartPadVPx = 13;
constexpr int kStartPadHPx = 48;

QString TextRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    return QString(
        "QDialog { background: %1; font-family: %2; }\n"
        "QLabel { background: transparent; color: %3; font-size: %4px; }\n"
        "QLabel#title { color: %5; font-size: %6px; font-weight: bold; }\n"
    ).arg(c.surface.modal, spec.metrics.typography.ui_font_family, c.text.secondary, QString::number(kTextPx),
          c.text.primary, QString::number(kTitlePx));
}

QString DotRules(const ThemeSpec& spec) {
    return QString(
        "QLabel[current=\"false\"], QLabel[current=\"true\"] {\n"
        "    min-width: %1px; max-width: %1px; min-height: %1px; max-height: %1px;\n"
        "    border-radius: %2px;\n"
        "    background: %3;\n"
        "}\n"
        "QLabel[current=\"true\"] { background: %4; }\n"
    ).arg(QString::number(kDotPx), QString::number(kDotPx / 2), spec.colors.border.hover, spec.colors.brand.primary_action);
}

QString CardRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    return QString(
        "QToolButton {\n"
        "    background: %1; color: %2; border: %3px solid %4; border-radius: %5px;\n"
        "    padding: %6px; font-size: %7px;\n"
        "}\n"
        "QToolButton:hover { border-color: %8; }\n"
        "QToolButton:focus { border-color: %9; }\n"
        "QToolButton:checked { background: %10; border-color: %11; color: %12; font-weight: bold; }\n"
    ).arg(c.surface.elevated, c.text.primary, QString::number(kCardBorderPx), c.border.standard,
          QString::number(spec.metrics.shape.radius_lg_px), QString::number(kCardPadPx), QString::number(kTextPx),
          c.border.hover, c.border.focus_soft)
     .arg(c.brand.primary_soft_bg, c.brand.primary_action, c.brand.primary_soft_text);
}

QString ButtonRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const QString main_buttons = QString(
        "QPushButton {\n"
        "    background: %1; color: %2; border: none; border-radius: %3px;\n"
        "    padding: %4px %5px; font-size: %6px; font-weight: bold;\n"
        "}\n"
        "QPushButton:hover, QPushButton:focus { background: %7; }\n"
        "QPushButton:pressed { background: %8; }\n"
    ).arg(c.brand.primary_action, c.text.on_accent, QString::number(spec.metrics.shape.radius_md_px),
          QString::number(kButtonPadVPx), QString::number(kButtonPadHPx), QString::number(kTextPx),
          c.brand.primary_action_hover, c.brand.primary_action_pressed);
    const QString quiet_and_start = QString(
        "QPushButton#skip, QPushButton#back { background: transparent; color: %1; font-weight: normal; }\n"
        "QPushButton#skip:hover, QPushButton#back:hover, QPushButton#skip:focus, QPushButton#back:focus {\n"
        "    background: %2; color: %3;\n"
        "}\n"
        "QPushButton#start { padding: %4px %5px; font-size: %6px; }\n"
    ).arg(c.text.secondary, c.surface.control, c.text.primary, QString::number(kStartPadVPx),
          QString::number(kStartPadHPx), QString::number(kTextPx + 2));
    return main_buttons + quiet_and_start;
}

} // namespace

QString DialogStyle(const ThemeSpec& spec) {
    return TextRules(spec) + DotRules(spec) + CardRules(spec) + ButtonRules(spec);
}

} // namespace Draw::ThemeProject::WelcomeTheme
