#pragma once

#include <QString>

namespace Draw {

/// Tipografia global e escalas de texto para interface e modais.
struct TypographyMetrics {
    QString ui_font_family;
    QString mono_font_family;

    int base_font_px = 0;
    int small_font_px = 0;
    int micro_font_px = 0;
    double preset_font_pt = 0.0;

    int subtitle_font_px = 0;
    int title_font_px = 0;
    int hero_font_px = 0;

    double body_line_height = 0.0;
    double compact_line_height = 0.0;
};

/// Espessuras de borda e raios de arredondamento compartilhados.
struct ShapeMetrics {
    int border_thin_px = 0;
    double border_active_px = 0.0;
    int border_focus_px = 0;

    int radius_xs_px = 0;
    int radius_sm_px = 0;
    int radius_md_px = 0;
    int radius_lg_px = 0;
};

/// Dimensões e espaçamentos da barra de menus e menus popup.
struct MenuMetrics {
    int bar_pad_v_px = 0;
    int bar_pad_h_px = 0;
    int bar_item_pad_v_px = 0;
    int bar_item_pad_h_px = 0;

    int popup_pad_px = 0;
    int popup_item_pad_top_px = 0;
    int popup_item_pad_right_px = 0;
    int popup_item_pad_bottom_px = 0;
    int popup_item_pad_left_px = 0;

    int separator_height_px = 0;
    int separator_margin_v_px = 0;
    int separator_margin_h_px = 0;

    int drop_menu_pad_px = 0;
    int drop_menu_item_pad_v_px = 0;
    int drop_menu_item_pad_h_px = 0;
    int drop_menu_font_px = 0;
};

/// Dimensões e espaçamentos dos painéis acopláveis (docks).
struct DockMetrics {
    int title_pad_v_px = 0;
    int title_pad_h_px = 0;
};

/// Paddings de botões padrão, compactos e de modais.
struct ButtonMetrics {
    int pad_v_px = 0;
    int pad_h_px = 0;

    int compact_pad_v_px = 0;
    int compact_pad_h_px = 0;

    int modal_pad_v_px = 0;
    int modal_pad_h_px = 0;

    int filter_pad_v_px = 0;
    int filter_pad_h_px = 0;

    int launcher_pad_v_px = 0;
    int launcher_pad_h_px = 0;

    int badge_pad_v_px = 0;
    int badge_pad_h_px = 0;
};

/// Espaçamentos de caixas de seleção, inputs numéricos, texto e grupos.
struct InputMetrics {
    int combo_pad_v_px = 0;
    int combo_pad_h_px = 0;
    int combo_dropdown_w_px = 0;
    int combo_popup_pad_px = 0;

    int line_pad_v_px = 0;
    int line_pad_h_px = 0;

    int search_pad_v_px = 0;
    int search_pad_h_px = 0;

    int editor_pad_px = 0;

    int group_margin_top_px = 0;
    int group_pad_top_px = 0;
    int group_title_left_px = 0;
    int group_title_pad_h_px = 0;
};

/// Dimensões das trilhas e manipuladores de controles deslizantes.
struct SliderMetrics {
    int groove_height_px = 0;
    int groove_radius_px = 0;

    int handle_size_px = 0;
    int handle_radius_px = 0;
    int handle_margin_v_px = 0;

    int filter_handle_size_px = 0;
    int filter_handle_radius_px = 0;
    int filter_handle_margin_v_px = 0;
};

/// Espaçamentos das barras de abas padrão e compactas.
struct TabMetrics {
    int pad_v_px = 0;
    int pad_h_px = 0;
    int margin_right_px = 0;
    int selected_top_border_px = 0;

    int compact_pad_v_px = 0;
    int compact_pad_h_px = 0;
};

/// Espaçamentos da barra de status inferior.
struct StatusBarMetrics {
    int label_pad_v_px = 0;
    int label_pad_h_px = 0;
};

/// Dimensões das barras de rolagem verticais e horizontais.
struct ScrollBarMetrics {
    int thickness_px = 0;
    int handle_min_len_px = 0;
    int handle_radius_px = 0;
    int compact_handle_min_len_px = 0;
};

/// Dimensões e espaçamentos das listas e linhas de camadas.
struct ListMetrics {
    int layer_item_pad_px = 0;
    int layer_row_margin_h_px = 0;
    int layer_row_margin_v_px = 0;
    int layer_row_spacing_px = 0;

    int layer_tag_width_px = 0;
    int layer_tag_height_px = 0;
    int layer_thumb_size_px = 0;
    int layer_btn_w_px = 0;
    int layer_btn_h_px = 0;
};

/// Espaçamentos de dicas flutuantes (tooltips).
struct TooltipMetrics {
    int pad_v_px = 0;
    int pad_h_px = 0;
};

/// Margens e espaçamentos internos dos modais do projeto.
struct ModalMetrics {
    int about_margin_h_px = 0;
    int about_margin_top_px = 0;
    int about_margin_bottom_px = 0;
    int about_spacing_px = 0;

    int sumi_margin_px = 0;
    int sumi_margin_bottom_px = 0;
    int sumi_spacing_px = 0;

    int filter_spacing_px = 0;
    int filter_grid_spacing_px = 0;

    int log_margin_px = 0;
    int log_spacing_px = 0;

    int brush_spacing_px = 0;
    int tip_preview_size_px = 0;
};

/// Tamanhos e espaçamentos dos painéis e barras exclusivas do workspace.
struct PanelMetrics {
    int panel_margin_px = 0;
    int panel_spacing_px = 0;

    int strip_width_px = 0;
    int strip_button_size_px = 0;
    int strip_icon_size_px = 0;
    int strip_margin_h_px = 0;
    int strip_margin_v_px = 0;
    int strip_spacing_px = 0;

    int brush_grid_height_px = 0;
    int brush_grid_margin_px = 0;
    int brush_grid_spacing_px = 0;
    int brush_cell_height_px = 0;

    int size_preset_height_px = 0;
    int size_preset_spacing_px = 0;
    int nudge_btn_w_px = 0;
    int nudge_btn_h_px = 0;

    int launcher_height_px = 0;
    int launcher_margin_h_px = 0;
    int launcher_margin_v_px = 0;
    int launcher_spacing_px = 0;

    int quickbar_height_px = 0;
    int quickbar_margin_h_px = 0;
    int quickbar_margin_v_px = 0;
    int quickbar_spacing_px = 0;
};

/// Conjunto completo de tamanhos e espaçamentos editáveis do tema.
struct ThemeMetrics {
    TypographyMetrics typography;
    ShapeMetrics shape;
    MenuMetrics menu;
    DockMetrics dock;
    ButtonMetrics button;
    InputMetrics input;
    SliderMetrics slider;
    TabMetrics tab;
    StatusBarMetrics statusbar;
    ScrollBarMetrics scrollbar;
    ListMetrics list;
    TooltipMetrics tooltip;
    ModalMetrics modal;
    PanelMetrics panel;
};

} // namespace Draw
