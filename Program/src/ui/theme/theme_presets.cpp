#include "theme_spec.hpp"

namespace Draw {

namespace {

SurfaceColors BuildSoftGraphiteSurfaces() {
    SurfaceColors s;
    s.window         = QStringLiteral("#202124");
    s.panel          = QStringLiteral("#252629");
    s.dock_body      = QStringLiteral("#26272A");
    s.elevated       = QStringLiteral("#292A2D");
    s.control        = QStringLiteral("#303135");
    s.control_hover  = QStringLiteral("#393A3F");
    s.menu_bar_hover = QStringLiteral("#303236");
    s.disabled       = QStringLiteral("#27282B");
    s.deep           = QStringLiteral("#18191C");
    s.modal          = QStringLiteral("#202124");
    s.overlay_rgba   = QStringLiteral("rgba(32, 33, 36, 232)");
    return s;
}

BorderColors BuildSoftGraphiteBorders() {
    BorderColors b;
    b.subtle     = QStringLiteral("#303135");
    b.standard   = QStringLiteral("#3A3B3F");
    b.control    = QStringLiteral("#414247");
    b.hover      = QStringLiteral("#505158");
    b.focus_soft = QStringLiteral("#626F79");
    b.focus      = QStringLiteral("#8297A5");
    b.swatch     = QStringLiteral("#5A5D66");
    return b;
}

TextColors BuildSoftGraphiteText() {
    TextColors t;
    t.primary        = QStringLiteral("#DADCE0");
    t.bright         = QStringLiteral("#E0E2E5");
    t.menu_bar       = QStringLiteral("#B8BBC2");
    t.menu_bar_hover = QStringLiteral("#E1E3E6");
    t.secondary      = QStringLiteral("#AEB2B9");
    t.muted          = QStringLiteral("#A5A8AE");
    t.disabled       = QStringLiteral("#686B72");
    t.on_accent      = QStringLiteral("#FFFFFF");
    return t;
}

BrandColors BuildSoftGraphiteBrand() {
    BrandColors br;
    br.primary               = QStringLiteral("#8297A5");
    br.primary_hover         = QStringLiteral("#A2B2BC");
    br.primary_soft_bg       = QStringLiteral("#39444D");
    br.primary_soft_border   = QStringLiteral("#718896");
    br.primary_soft_text     = QStringLiteral("#DCE7ED");
    br.primary_menu_selected = QStringLiteral("#3B424A");

    br.primary_action         = QStringLiteral("#2563EB");
    br.primary_action_hover   = QStringLiteral("#3B82F6");
    br.primary_action_pressed = QStringLiteral("#1D4ED8");

    br.secondary            = QStringLiteral("#A855F7");
    br.secondary_text       = QStringLiteral("#C084FC");
    br.secondary_soft_bg    = QStringLiteral("#322544");
    br.secondary_dim_bg     = QStringLiteral("#261C36");
    br.secondary_dim_border = QStringLiteral("#7E22CE");

    br.secondary_action       = QStringLiteral("#303135");
    br.secondary_action_hover = QStringLiteral("#393A3F");
    return br;
}

SemanticColors BuildSoftGraphiteSemantics() {
    SemanticColors sem;
    sem.accent_info          = QStringLiteral("#38BDF8");
    sem.accent_info_bg       = QStringLiteral("#1E293B");
    sem.accent_info_bg_hover = QStringLiteral("#223249");

    sem.raster_active_bg       = QStringLiteral("#1C2B42");
    sem.raster_active_border   = QStringLiteral("#3B82F6");
    sem.raster_selected_bg     = QStringLiteral("#182336");
    sem.raster_selected_border = QStringLiteral("#2563EB");

    sem.success       = QStringLiteral("#059669");
    sem.success_hover = QStringLiteral("#10B981");
    sem.confirm       = QStringLiteral("#2E7D32");
    sem.danger        = QStringLiteral("#F43F5E");

    sem.scrollbar_handle       = QStringLiteral("#494B50");
    sem.scrollbar_handle_hover = QStringLiteral("#686B72");

    sem.cell_hover_bg     = QStringLiteral("#2B2E38");
    sem.cell_hover_border = QStringLiteral("#434959");
    sem.cell_idle_bg      = QStringLiteral("#1D1E22");
    sem.cell_idle_border  = QStringLiteral("#2E3036");
    return sem;
}

TypographyMetrics BuildDefaultTypography() {
    TypographyMetrics ty;
    ty.ui_font_family      = QStringLiteral("'Segoe UI', 'SF Pro Text', 'Noto Sans', sans-serif");
    ty.mono_font_family    = QStringLiteral("'Consolas', 'DejaVu Sans Mono', monospace");
    ty.base_font_px        = 11;
    ty.small_font_px       = 10;
    ty.micro_font_px       = 9;
    ty.preset_font_pt      = 8.5;
    ty.subtitle_font_px    = 12;
    ty.title_font_px       = 16;
    ty.hero_font_px        = 20;
    ty.body_line_height    = 1.4;
    ty.compact_line_height = 1.0;
    return ty;
}

ShapeMetrics BuildDefaultShape() {
    ShapeMetrics sh;
    sh.border_thin_px   = 1;
    sh.border_active_px = 1.5;
    sh.border_focus_px  = 2;
    sh.radius_xs_px     = 2;
    sh.radius_sm_px     = 3;
    sh.radius_md_px     = 4;
    sh.radius_lg_px     = 6;
    return sh;
}

void PopulateWidgetMetrics(ThemeMetrics& m) {
    m.menu = MenuMetrics{
        .bar_pad_v_px             = 2,
        .bar_pad_h_px             = 4,
        .bar_item_pad_v_px        = 4,
        .bar_item_pad_h_px        = 8,
        .popup_pad_px             = 4,
        .popup_item_pad_top_px    = 5,
        .popup_item_pad_right_px  = 22,
        .popup_item_pad_bottom_px = 5,
        .popup_item_pad_left_px   = 12,
        .separator_height_px      = 1,
        .separator_margin_v_px    = 4,
        .separator_margin_h_px    = 6,
        .drop_menu_pad_px         = 4,
        .drop_menu_item_pad_v_px  = 6,
        .drop_menu_item_pad_h_px  = 18,
        .drop_menu_font_px        = 12,
    };

    m.dock = DockMetrics{
        .title_pad_v_px = 6,
        .title_pad_h_px = 8,
    };

    m.button = ButtonMetrics{
        .pad_v_px          = 4,
        .pad_h_px          = 8,
        .compact_pad_v_px  = 4,
        .compact_pad_h_px  = 6,
        .modal_pad_v_px    = 6,
        .modal_pad_h_px    = 16,
        .filter_pad_v_px   = 5,
        .filter_pad_h_px   = 12,
        .launcher_pad_v_px = 2,
        .launcher_pad_h_px = 7,
        .badge_pad_v_px    = 1,
        .badge_pad_h_px    = 5,
    };

    m.input = InputMetrics{
        .combo_pad_v_px       = 3,
        .combo_pad_h_px       = 6,
        .combo_dropdown_w_px  = 18,
        .combo_popup_pad_px   = 2,
        .line_pad_v_px        = 4,
        .line_pad_h_px        = 6,
        .search_pad_v_px      = 1,
        .search_pad_h_px      = 4,
        .editor_pad_px        = 6,
        .group_margin_top_px  = 6,
        .group_pad_top_px     = 10,
        .group_title_left_px  = 8,
        .group_title_pad_h_px = 4,
    };

    m.slider = SliderMetrics{
        .groove_height_px         = 4,
        .groove_radius_px         = 2,
        .handle_size_px           = 12,
        .handle_radius_px         = 6,
        .handle_margin_v_px       = -4,
        .filter_handle_size_px    = 14,
        .filter_handle_radius_px  = 7,
        .filter_handle_margin_v_px = -5,
    };

    m.tab = TabMetrics{
        .pad_v_px               = 5,
        .pad_h_px               = 10,
        .margin_right_px        = 2,
        .selected_top_border_px = 2,
        .compact_pad_v_px       = 2,
        .compact_pad_h_px       = 6,
    };

    m.statusbar = StatusBarMetrics{
        .label_pad_v_px = 1,
        .label_pad_h_px = 6,
    };

    m.scrollbar = ScrollBarMetrics{
        .thickness_px              = 6,
        .handle_min_len_px         = 20,
        .handle_radius_px          = 3,
        .compact_handle_min_len_px = 16,
    };

    m.list = ListMetrics{
        .layer_item_pad_px     = 1,
        .layer_row_margin_h_px = 3,
        .layer_row_margin_v_px = 2,
        .layer_row_spacing_px  = 4,
        .layer_tag_width_px    = 3,
        .layer_tag_height_px   = 32,
        .layer_thumb_size_px   = 30,
        .layer_btn_w_px        = 18,
        .layer_btn_h_px        = 16,
    };

    m.tooltip = TooltipMetrics{
        .pad_v_px = 4,
        .pad_h_px = 7,
    };

    m.modal = ModalMetrics{
        .about_margin_h_px      = 20,
        .about_margin_top_px    = 20,
        .about_margin_bottom_px = 16,
        .about_spacing_px       = 12,
        .sumi_margin_px         = 16,
        .sumi_margin_bottom_px  = 14,
        .sumi_spacing_px        = 10,
        .filter_spacing_px      = 10,
        .filter_grid_spacing_px = 8,
        .log_margin_px          = 12,
        .log_spacing_px         = 8,
        .brush_spacing_px       = 12,
        .tip_preview_size_px    = 54,
    };

    m.panel = PanelMetrics{
        .panel_margin_px        = 4,
        .panel_spacing_px       = 4,
        .strip_width_px         = 34,
        .strip_button_size_px   = 28,
        .strip_icon_size_px     = 18,
        .strip_margin_h_px      = 3,
        .strip_margin_v_px      = 4,
        .strip_spacing_px       = 2,
        .brush_grid_height_px   = 105,
        .brush_grid_margin_px   = 2,
        .brush_grid_spacing_px  = 2,
        .brush_cell_height_px   = 29,
        .size_preset_height_px  = 20,
        .size_preset_spacing_px = 2,
        .nudge_btn_w_px         = 30,
        .nudge_btn_h_px         = 24,
        .launcher_height_px     = 30,
        .launcher_margin_h_px   = 4,
        .launcher_margin_v_px   = 2,
        .launcher_spacing_px    = 3,
        .quickbar_height_px     = 38,
        .quickbar_margin_h_px   = 10,
        .quickbar_margin_v_px   = 5,
        .quickbar_spacing_px    = 6,
    };
}

} // namespace

ThemeSpec ThemePresets::SoftGraphite() {
    ThemeSpec spec;
    spec.colors.surface  = BuildSoftGraphiteSurfaces();
    spec.colors.border   = BuildSoftGraphiteBorders();
    spec.colors.text     = BuildSoftGraphiteText();
    spec.colors.brand    = BuildSoftGraphiteBrand();
    spec.colors.semantic = BuildSoftGraphiteSemantics();

    spec.metrics.typography = BuildDefaultTypography();
    spec.metrics.shape      = BuildDefaultShape();
    PopulateWidgetMetrics(spec.metrics);
    return spec;
}

} // namespace Draw
