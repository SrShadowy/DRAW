#include "segmented_tabs.hpp"

#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include <QTabBar>
#include <QTabWidget>
#include <utility>

namespace Draw {

namespace {

constexpr int kRailPaddingPx = 3;
constexpr int kTabPaddingVPx = 5;
constexpr int kTabPaddingHPx = 4;
constexpr int kPageGapPx = 4;

QString SegmentedStyle() {
    const ThemeSpec& theme = Theme::Active();
    const auto& c = theme.colors;
    const int radius = theme.metrics.shape.radius_lg_px;
    return QStringLiteral(
        "QTabWidget::pane { border: none; background: transparent; margin-top: %1px; }"
        "QTabBar { background: %2; border-radius: %3px; }"
        "QTabBar::tab { background: transparent; color: %4; border: none; border-radius: %5px; margin: %6px;"
        " padding: %7px %8px; font-weight: 600; }"
        "QTabBar::tab:hover:!selected { color: %9; }")
               .arg(QString::number(kPageGapPx), c.surface.control, QString::number(radius), c.text.secondary,
                    QString::number(radius - kRailPaddingPx / 2), QString::number(kRailPaddingPx),
                    QString::number(kTabPaddingVPx), QString::number(kTabPaddingHPx), c.text.primary) +
           QStringLiteral("QTabBar::tab:selected { background: %1; color: %2; border: none; }")
               .arg(c.surface.window, c.text.primary);
}

} // namespace

void UseSegmentedTabs(QTabWidget& tabs) {
    QTabBar* bar = tabs.tabBar();
    bar->setAttribute(Qt::WA_StyledBackground);   // o trilho é o fundo da barra
    tabs.setDocumentMode(true);   // sem isto a barra fica do tamanho das abas, e não da largura toda
    bar->setDrawBase(false);      // depois: o modo documento mexe nestes dois
    bar->setExpanding(true);
    LiveTheme::Style(tabs, SegmentedStyle);
}

void LeaveSegmentedTabs(QTabWidget& tabs, std::function<QString()> own_style) {
    tabs.setDocumentMode(false);
    tabs.tabBar()->setAttribute(Qt::WA_StyledBackground, false);
    LiveTheme::Style(tabs, std::move(own_style));
}

} // namespace Draw
