#include "theme.hpp"
#include "app_palette.hpp"
#include "live_theme.hpp"
#include "fields/window_field.hpp"
#include "fields/menu_field.hpp"
#include "fields/dock_field.hpp"
#include "fields/button_field.hpp"
#include "fields/input_field.hpp"
#include "fields/slider_field.hpp"
#include "fields/tab_field.hpp"
#include "fields/statusbar_field.hpp"
#include "fields/scrollbar_field.hpp"
#include "fields/list_field.hpp"
#include "fields/tooltip_field.hpp"
#include <QApplication>

namespace Draw {

namespace {

ThemeSpec& ActiveSpecStorage() {
    static ThemeSpec instance = ThemePresets::SoftGraphite();
    return instance;
}

quint64 g_revision = 1;

} // namespace

quint64 Theme::Revision() {
    return g_revision;
}

const ThemeSpec& Theme::Active() {
    return ActiveSpecStorage();
}

void Theme::SetActive(const ThemeSpec& spec) {
    ActiveSpecStorage() = spec;
    ++g_revision;
}

void Theme::ResetDefault() {
    SetActive(ThemePresets::SoftGraphite());
}

QString Theme::BuildStyleSheet(const ThemeSpec& spec) {
    QString qss;
    qss += ThemeFields::BuildWindowStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildMenuStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildDockStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildButtonStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildInputStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildSliderStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildTabStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildStatusBarStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildScrollBarStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildListStyle(spec);
    qss += QLatin1Char('\n');
    qss += ThemeFields::BuildTooltipStyle(spec);
    return qss;
}

QString Theme::InkStyleSheet() {
    return BuildStyleSheet(Active());
}

void Theme::Apply(QWidget* widget) {
    Apply(widget, Active());
}

void Theme::Apply(QWidget* widget, const ThemeSpec& spec) {
    if (widget) {
        widget->setStyleSheet(BuildStyleSheet(spec));
    }
}

void Theme::ApplyToOpenApplication() {
    if (!QApplication::instance()) {
        return;
    }
    AppPalette::ApplyToApplication(Active());
    const QString qss = InkStyleSheet();
    for (QWidget* top : QApplication::topLevelWidgets()) {
        if (top && top->inherits("QMainWindow")) {
            top->setStyleSheet(qss);
        }
    }
    LiveTheme::NotifyChanged();
}

} // namespace Draw
