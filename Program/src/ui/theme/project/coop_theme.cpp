#include "coop_theme.hpp"

#include <QLatin1String>
#include <QStyle>
#include <QWidget>

namespace Draw::ThemeProject::CoopTheme {

namespace {

constexpr int kBodyExtraPx = 1;      // sobre o texto base: estas janelas são para ler, não painéis densos
constexpr int kSectionExtraPx = 2;
constexpr int kCodePx = 28;          // o convite, para ditar e conferir de longe
constexpr int kCodeSpacingPx = 2;
constexpr int kButtonPadVPx = 5;
constexpr int kButtonPadHPx = 12;
constexpr int kFieldPadVPx = 5;
constexpr int kFieldPadHPx = 8;
constexpr int kRadioPx = 14;
constexpr int kRadioThinPx = 1;
constexpr int kRadioThickPx = 5;
constexpr int kLinkBackAlpha = 38;   // fundo do aviso da conexão: a própria cor, bem diluída
constexpr char kWarning[] = "#F5A623";   // o âmbar dos avisos sobre o canvas (canvas_busy_overlay.cpp)

QString Px(int value) {
    return QString::number(value) + QStringLiteral("px");
}

QString Diluted(const QColor& color) {
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red()).arg(color.green()).arg(color.blue()).arg(kLinkBackAlpha);
}

QString TextRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    QString qss = QStringLiteral(
        "QLabel, QRadioButton { background: transparent; font-size: %1; color: %2; }\n"
        "QLabel[role=\"title\"] { font-size: %3; font-weight: bold; color: %4; }\n"
        "QLabel[role=\"section\"] { font-size: %5; font-weight: bold; color: %4; }\n"
        "QLabel[role=\"code\"] { font-size: %6; font-weight: bold; letter-spacing: %7; color: %4; }\n"
        "QRadioButton { font-weight: bold; color: %4; }\n")
        .arg(Px(ty.base_font_px + kBodyExtraPx), c.text.primary, Px(ty.hero_font_px), c.text.bright,
             Px(ty.base_font_px + kSectionExtraPx), Px(kCodePx), Px(kCodeSpacingPx));
    // A bolinha: sem regra própria ela some no tema escuro. A marcada é um anel grosso da cor da marca.
    qss += QStringLiteral(
        "QRadioButton::indicator { width: %1; height: %1; border: %2 solid %3; border-radius: %4; background: %5; }\n"
        "QRadioButton::indicator:checked { width: %6; height: %6; border: %7 solid %8; background: %9; }\n")
        .arg(Px(kRadioPx - 2 * kRadioThinPx), Px(kRadioThinPx), c.text.secondary, Px(kRadioPx / 2), c.surface.deep,
             Px(kRadioPx - 2 * kRadioThickPx), Px(kRadioThickPx), c.brand.primary_action, c.text.on_accent);
    for (const char* role : {"hint", "good", "warn", "bad"}) {
        qss += QStringLiteral("QLabel[role=\"%1\"] { color: %2; }\n")
                   .arg(QLatin1String(role), RoleColor(role, spec).name());
    }
    return qss;
}

QString FrameRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    QString qss = QStringLiteral(
        "QFrame[role=\"card\"] { background: %1; border: none; border-radius: %2; }\n"
        "QFrame[role=\"option\"] { background: %3; border: %4 solid %5; border-radius: %2; }\n"
        "QFrame[role=\"option\"][chosen=\"true\"] { background: %6; border-color: %7; }\n"
        "QFrame[role=\"codebox\"] { background: %8; border: %4 solid %5; border-radius: %2; }\n"
        "QFrame[role=\"codebox\"] > QWidget#boxServer { background: transparent; }\n"
        "QFrame[role=\"line\"] { background: %5; border: none; }\n")
        .arg(c.surface.elevated, Px(sh.radius_lg_px), c.surface.panel, Px(sh.border_thin_px), c.border.standard,
             c.semantic.raster_active_bg, c.semantic.raster_active_border, c.surface.deep);
    const std::pair<const char*, const char*> links[] = {{"linkgood", "good"}, {"linkwarn", "warn"}, {"linkbad", "bad"}};
    for (const auto& [frame, tone] : links) {
        qss += QStringLiteral("QFrame[role=\"%1\"] { background: %2; border: none; border-radius: %3; }\n")
                   .arg(QLatin1String(frame), Diluted(RoleColor(tone, spec)), Px(sh.radius_lg_px));
    }
    return qss;
}

QString ButtonRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    const QString font = Px(spec.metrics.typography.base_font_px + kBodyExtraPx);
    const QString plain = QStringLiteral(
        "QPushButton { font-size: %1; font-weight: bold; padding: %2 %3; border-radius: %4;"
        " border: %5 solid %6; background: %7; color: %8; }\n"
        "QPushButton:hover { background: %9; }\n")
        .arg(font, Px(kButtonPadVPx), Px(kButtonPadHPx), Px(sh.radius_md_px), Px(sh.border_thin_px), c.border.hover,
             c.surface.control, c.text.bright, c.surface.control_hover);
    const QString primary = QStringLiteral(
        "QPushButton[role=\"primary\"] { background: %1; border-color: %1; color: %2; }\n"
        "QPushButton[role=\"primary\"]:hover { background: %3; border-color: %3; }\n"
        "QPushButton[role=\"primary\"]:pressed { background: %4; border-color: %4; }\n"
        "QPushButton[role=\"primary\"]:disabled { background: %5; border-color: %6; color: %7; }\n")
        .arg(c.brand.primary_action, c.text.on_accent, c.brand.primary_action_hover, c.brand.primary_action_pressed,
             c.surface.disabled, c.border.subtle, c.text.disabled);
    const QString link = QStringLiteral(
        "QPushButton[role=\"link\"] { background: transparent; border: none; padding: %1 0px; font-weight: normal;"
        " text-align: left; text-decoration: underline; color: %2; }\n"
        "QPushButton[role=\"link\"]:hover, QPushButton[role=\"link\"]:focus { color: %3; }\n"
        "QPushButton:focus { border-color: %4; }\n"
        "QToolButton { background: transparent; border: %5 solid transparent; border-radius: %6; padding: %1; }\n"
        "QToolButton:hover { background: %7; }\n"
        "QToolButton:focus { border-color: %4; }\n")
        .arg(Px(kButtonPadVPx), c.brand.primary_hover, c.text.bright, c.border.focus, Px(sh.border_thin_px),
             Px(sh.radius_md_px), c.surface.control_hover);
    return plain + primary + link;
}

QString FieldRules(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    return QStringLiteral(
        "QLineEdit, QComboBox, QSpinBox { font-size: %1; padding: %2 %3; background: %4; border-color: %5; color: %7; }\n"
        "QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: %6; }\n"
        "QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }\n"
        "QListWidget { background: transparent; border: none; font-size: %1; }\n"
        "QWidget#personRow { background: transparent; }\n")   // fica por cima do nome
        .arg(Px(spec.metrics.typography.base_font_px + kBodyExtraPx), Px(kFieldPadVPx), Px(kFieldPadHPx),
             c.surface.deep, c.border.hover, c.brand.primary, c.text.bright);
}

void Repolish(QWidget* widget) {
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

QColor RoleColor(const char* role, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const QLatin1String name(role);
    if (name == QLatin1String("good")) {
        return ThemeColors::ToQColor(c.semantic.success_hover);
    }
    if (name == QLatin1String("warn")) {
        return QColor(QLatin1String(kWarning));
    }
    return ThemeColors::ToQColor(name == QLatin1String("bad") ? c.semantic.danger : c.text.secondary);
}

QString BuildStyle(const ThemeSpec& spec) {
    return QStringLiteral("QDialog { background: %1; }\n").arg(spec.colors.surface.modal) + TextRules(spec) +
           FrameRules(spec) + ButtonRules(spec) + FieldRules(spec);
}

void Apply(QWidget* widget, const ThemeSpec& spec) {
    if (widget) {
        widget->setStyleSheet(BuildStyle(spec));
    }
}

void SetRole(QWidget* widget, const char* role) {
    if (widget->property("role").toString() != QLatin1String(role)) {
        widget->setProperty("role", QString::fromLatin1(role));
        Repolish(widget);
    }
}

void SetChosen(QWidget* frame, bool chosen) {
    if (frame->property("chosen").toBool() != chosen) {
        frame->setProperty("chosen", chosen);
        Repolish(frame);
    }
}

} // namespace Draw::ThemeProject::CoopTheme
