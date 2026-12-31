// Painel de camadas nas interfaces por zonas: fundo no lugar de moldura.

#include "layer_panel_theme.hpp"

namespace Draw::ThemeProject::LayerPanelTheme {

namespace {

constexpr int kChipPadVPx = 5;
constexpr int kChipPadHPx = 6;

} // namespace

// Os textos deixam ver o fundo da linha: a folha geral dá a cada um o fundo da janela.
QString CleanRowStyle(bool is_active, bool is_selected, const ThemeSpec& spec) {
    const QString see_through = QStringLiteral("QWidget#LayerRow QLabel { background: transparent; }");
    const auto& c = spec.colors;
    const QString radius = QString::number(spec.metrics.shape.radius_lg_px);
    if (is_active || is_selected) {
        return QStringLiteral("QWidget#LayerRow { background: %1; border: none; border-radius: %2px; }")
                   .arg(is_active ? c.brand.primary_soft_bg : c.surface.control, radius) + see_through;
    }
    return QStringLiteral(
        "QWidget#LayerRow { background: transparent; border: none; border-radius: %1px; }"
        "QWidget#LayerRow:hover { background: %2; }")
        .arg(radius, c.surface.control_hover) + see_through;
}

QString CleanListStyle(const ThemeSpec&) {
    return QStringLiteral(
        "QListWidget { background: transparent; border: none; outline: none; }"
        "QListWidget::item { border: none; padding: 1px 0px; }"
        "QListWidget::item:selected, QListWidget::item:hover { background: transparent; }");
}

QString ChipButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    return QStringLiteral(
        "QToolButton { background: %1; color: %2; border: none; border-radius: %3px; padding: %4px %5px; font-size: %6px; }"
        "QToolButton:hover { background: %7; }"
        "QToolButton:checked { background: %8; color: %9; }"
        "QToolButton::menu-indicator { image: none; }")
        .arg(c.surface.control, c.text.primary, QString::number(spec.metrics.shape.radius_lg_px),
             QString::number(kChipPadVPx), QString::number(kChipPadHPx),
             QString::number(spec.metrics.typography.small_font_px), c.surface.control_hover,
             c.brand.primary_soft_bg, c.brand.primary_soft_text);
}

} // namespace Draw::ThemeProject::LayerPanelTheme
