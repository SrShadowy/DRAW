#pragma once

#include <QColor>
#include <QString>

namespace Draw {

/// Cores de superfícies e camadas de profundidade da interface.
struct SurfaceColors {
    QString window;
    QString panel;
    QString dock_body;
    QString elevated;
    QString control;
    QString control_hover;
    QString menu_bar_hover;
    QString disabled;
    QString deep;
    QString modal;
    QString overlay_rgba;
};

/// Cores de bordas, separadores e estados de foco.
struct BorderColors {
    QString subtle;
    QString standard;
    QString control;
    QString hover;
    QString focus_soft;
    QString focus;
    QString swatch;
};

/// Cores tipográficas e hierarquia de leitura.
struct TextColors {
    QString primary;
    QString bright;
    QString menu_bar;
    QString menu_bar_hover;
    QString secondary;
    QString muted;
    QString disabled;
    QString on_accent;
};

/// Cores de identidade (primária, secundária e ações principais).
struct BrandColors {
    QString primary;
    QString primary_hover;
    QString primary_soft_bg;
    QString primary_soft_border;
    QString primary_soft_text;
    QString primary_menu_selected;

    QString primary_action;
    QString primary_action_hover;
    QString primary_action_pressed;

    QString secondary;
    QString secondary_text;
    QString secondary_soft_bg;
    QString secondary_dim_bg;
    QString secondary_dim_border;

    QString secondary_action;
    QString secondary_action_hover;
};

/// Cores semânticas aplicadas em estados específicos do projeto DRAW.
struct SemanticColors {
    QString accent_info;
    QString accent_info_bg;
    QString accent_info_bg_hover;

    QString raster_active_bg;
    QString raster_active_border;
    QString raster_selected_bg;
    QString raster_selected_border;

    QString success;
    QString success_hover;
    QString confirm;
    QString danger;

    QString scrollbar_handle;
    QString scrollbar_handle_hover;

    QString cell_hover_bg;
    QString cell_hover_border;
    QString cell_idle_bg;
    QString cell_idle_border;
};

/// Paleta completa de cores do sistema de temas do DRAW.
struct ThemePalette {
    SurfaceColors surface;
    BorderColors border;
    TextColors text;
    BrandColors brand;
    SemanticColors semantic;
};

namespace ThemeColors {

/// Converte uma string CSS hexadecimal (#RRGGBB ou #AARRGGBB) para QColor.
[[nodiscard]] inline QColor ToQColor(const QString& hex) {
    return QColor(hex);
}

} // namespace ThemeColors

} // namespace Draw
