#include "layer_panel_theme.hpp"
#include "../live_theme.hpp"
#include "../fields/menu_field.hpp"
#include "../../common/ui_text.hpp"

namespace Draw::ThemeProject::LayerPanelTheme {

QString PanelTitleStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-weight: bold; color: %1; font-size: %2px;")
        .arg(c.semantic.accent_info, QString::number(ty.base_font_px));
}

QString SearchInputStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& in = spec.metrics.input;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;

    return QString(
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
          QString::number(sh.radius_sm_px),
          QString::number(in.search_pad_v_px),
          QString::number(in.search_pad_h_px),
          QString::number(ty.small_font_px),
          c.brand.primary);
}

QString LayerListStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ls = spec.metrics.list;
    const auto& sh = spec.metrics.shape;

    return QString(
        "QListWidget {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    outline: none;\n"
        "}\n"
        "QListWidget::item {\n"
        "    border-bottom: %2px solid %4;\n"
        "    padding: %5px;\n"
        "}\n"
        "QListWidget::item:selected {\n"
        "    background: transparent;\n"
        "}\n"
    ).arg(c.surface.deep,
          QString::number(sh.border_thin_px),
          c.border.subtle,
          c.surface.window,
          QString::number(ls.layer_item_pad_px));
}

QString RowStyle(bool is_active, bool is_selected, bool is_folder, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    if (is_active) {
        const QString& bg = is_folder ? c.brand.secondary_soft_bg : c.semantic.raster_active_bg;
        const QString& bd = is_folder ? c.brand.secondary : c.semantic.raster_active_border;
        return QString(
            "QWidget#LayerRow {\n"
            "    background: %1;\n"
            "    border: %2px solid %3;\n"
            "    border-radius: %4px;\n"
            "}"
        ).arg(bg,
              QString::number(sh.border_active_px),
              bd,
              QString::number(sh.radius_sm_px));
    }

    if (is_selected) {
        const QString& bg = is_folder ? c.brand.secondary_dim_bg : c.semantic.raster_selected_bg;
        const QString& bd = is_folder ? c.brand.secondary_dim_border : c.semantic.raster_selected_border;
        return QString(
            "QWidget#LayerRow {\n"
            "    background: %1;\n"
            "    border: %2px solid %3;\n"
            "    border-radius: %4px;\n"
            "}"
        ).arg(bg,
              QString::number(sh.border_thin_px),
              bd,
              QString::number(sh.radius_sm_px));
    }

    return QString(
        "QWidget#LayerRow {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "}\n"
        "QWidget#LayerRow:hover {\n"
        "    background: %5;\n"
        "    border-color: %6;\n"
        "}"
    ).arg(c.surface.panel,
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sh.radius_sm_px),
          c.surface.elevated,
          c.border.standard);
}

QString ColorTagStyle(const QString& color_hex, const ThemeSpec& spec) {
    if (color_hex.isEmpty()) {
        return QStringLiteral("background: transparent;");
    }
    return QString("background: %1; border-radius: %2px;")
        .arg(color_hex, QString::number(spec.metrics.shape.radius_xs_px / 2));
}

QString MiniIconButtonStyle(bool accent_hover, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    if (accent_hover) {
        return QString(
            "QPushButton {\n"
            "    background: %1;\n"
            "    border: %2px solid %3;\n"
            "    border-radius: %4px;\n"
            "    padding: 0px;\n"
            "}\n"
            "QPushButton:hover {\n"
            "    background: %5;\n"
            "    border-color: %6;\n"
            "}"
        ).arg(c.surface.deep,
              QString::number(sh.border_thin_px),
              c.border.subtle,
              QString::number(sh.radius_xs_px),
              c.surface.control,
              c.semantic.accent_info);
    }

    return QString(
        "QPushButton {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "    padding: 0px;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background: %5;\n"
        "}"
    ).arg(c.surface.deep,
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sh.radius_xs_px),
          c.surface.control);
}

QString FoldButtonStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    return QString(
        "QPushButton {\n"
        "    border: none;\n"
        "    background: transparent;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    background: %1;\n"
        "    border-radius: %2px;\n"
        "}"
    ).arg(c.surface.control, QString::number(sh.radius_xs_px));
}

QString ClipButtonStyle() {
    return QStringLiteral("QPushButton { background: transparent; border: none; }");
}

QString ThumbnailStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    return QString(
        "border: %1px solid %2;\n"
        "border-radius: %3px;\n"
        "background: %4;"
    ).arg(QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_xs_px),
          c.surface.deep);
}

QString LayerNameStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("color: %1; font-size: %2px; font-weight: bold; padding: 0px;")
        .arg(c.text.bright, QString::number(ty.base_font_px));
}

QString LayerSubtitleStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("color: %1; font-size: %2px; padding: 0px;")
        .arg(c.text.muted, QString::number(ty.small_font_px));
}

QString LayerSubtitleHtml(const QString& mode_str,
                          int opacity_pct,
                          bool is_folder,
                          bool is_clipping,
                          const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const QString& mode_color = is_folder ? c.brand.secondary_text : c.semantic.accent_info;
    QString subtitle = QString("<span style='color: %1;'>%2</span> %3%")
                           .arg(mode_color, mode_str, QString::number(opacity_pct));
    if (is_clipping) {
        subtitle = QString("<span style='color: %1;'>%2</span> | ").arg(c.semantic.danger, UiText::tr("Recorte", "camada")) + subtitle;
    }
    return subtitle;
}

QString ContextMenuStyle(const ThemeSpec& spec) {
    return ThemeFields::BuildContextMenuStyle(spec);
}

QString BlendComboStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;
    const auto& in = spec.metrics.input;

    return QString(
        "QComboBox {\n"
        "    font-size: %1px;\n"
        "    background: %2;\n"
        "    color: %3;\n"
        "    border: %4px solid %5;\n"
        "    padding: %6px %7px;\n"
        "}"
    ).arg(QString::number(ty.base_font_px),
          c.surface.panel,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(in.search_pad_h_px / 2),
          QString::number(in.search_pad_h_px));
}

QString OpacityLabelStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; color: %2;")
        .arg(QString::number(ty.small_font_px), c.text.muted);
}

QString OpacityValueStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("font-size: %1px; color: %2; font-weight: bold;")
        .arg(QString::number(ty.small_font_px), c.text.primary);
}

QString LockAlphaCheckStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("QCheckBox { font-size: %1px; color: %2; }")
        .arg(QString::number(ty.small_font_px), c.text.primary);
}

QString ClippingCheckStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& ty = spec.metrics.typography;
    return QString("QCheckBox { font-size: %1px; color: %2; }")
        .arg(QString::number(ty.small_font_px), c.semantic.accent_info);
}

QString LayerColorToggleStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;
    const auto& b = spec.metrics.button;

    const QString base_rule = QString(
        "QToolButton {\n"
        "    font-size: %1px;\n"
        "    color: %2;\n"
        "    background: %3;\n"
        "    border: %4px solid %5;\n"
        "    border-radius: %6px;\n"
        "    padding: %7px %8px;\n"
        "}\n"
    ).arg(QString::number(ty.small_font_px),
          c.text.primary,
          c.surface.control,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_sm_px),
          QString::number(b.launcher_pad_v_px),
          QString::number(b.pad_v_px));

    const QString state_rules = QString(
        "QToolButton:checked {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    color: %4;\n"
        "    font-weight: bold;\n"
        "}\n"
        "QToolButton:hover {\n"
        "    border: %2px solid %4;\n"
        "}"
    ).arg(c.semantic.raster_active_bg,
          QString::number(sh.border_thin_px),
          c.semantic.raster_active_border,
          c.semantic.accent_info);

    return base_rule + state_rules;
}

QString ColorSwatchStyle(const QColor& color, const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    return QString(
        "QPushButton {\n"
        "    background-color: %1;\n"
        "    border: %2px solid %3;\n"
        "    border-radius: %4px;\n"
        "}\n"
        "QPushButton:hover {\n"
        "    border: %2px solid %5;\n"
        "}"
    ).arg(color.name(),
          QString::number(sh.border_active_px),
          c.border.swatch,
          QString::number(sh.radius_xs_px),
          LiveTheme::TextOnSoftFill(spec));
}

} // namespace Draw::ThemeProject::LayerPanelTheme
