// Os temas do DRAW novo, claro e escuro: superfícies neutras e um azul só, para o que está escolhido e
// para a ação principal. As medidas são as do Soft Graphite, com cantos um pouco mais redondos.
#include "../../core/base/ui_text_mark.hpp"
#include "theme_spec.hpp"

namespace Draw {

namespace {

constexpr int kRadiusSmallPx = 4;
constexpr int kRadiusMediumPx = 6;
constexpr int kRadiusLargePx = 8;

ThemeSpec WithNewShape() {
    ThemeSpec spec = ThemePresets::SoftGraphite();
    spec.metrics.shape.radius_sm_px = kRadiusSmallPx;
    spec.metrics.shape.radius_md_px = kRadiusMediumPx;
    spec.metrics.shape.radius_lg_px = kRadiusLargePx;
    return spec;
}

} // namespace

ThemeSpec ThemePresets::DrawDark() {
    ThemeSpec spec = WithNewShape();
    SurfaceColors& s = spec.colors.surface;
    s.window         = QStringLiteral("#1E1F22");
    s.panel          = QStringLiteral("#1E1F22");
    s.dock_body      = QStringLiteral("#1E1F22");
    s.elevated       = QStringLiteral("#25272B");
    s.control        = QStringLiteral("#2B2D31");
    s.control_hover  = QStringLiteral("#363940");
    s.menu_bar_hover = QStringLiteral("#2B2D31");
    s.disabled       = QStringLiteral("#222326");
    s.deep           = QStringLiteral("#17181A");
    s.modal          = QStringLiteral("#1E1F22");
    s.overlay_rgba   = QStringLiteral("rgba(30, 31, 34, 236)");

    BorderColors& b = spec.colors.border;
    b.subtle     = QStringLiteral("#2B2D31");
    b.standard   = QStringLiteral("#383A40");
    b.control    = QStringLiteral("#3F4249");
    b.hover      = QStringLiteral("#565A64");
    b.focus_soft = QStringLiteral("#4A5C9E");
    b.focus      = QStringLiteral("#6C88F7");
    b.swatch     = QStringLiteral("#5C606A");

    TextColors& t = spec.colors.text;
    t.primary        = QStringLiteral("#F1F2F4");
    t.bright         = QStringLiteral("#FFFFFF");
    t.menu_bar       = QStringLiteral("#D3D6DC");
    t.menu_bar_hover = QStringLiteral("#FFFFFF");
    t.secondary      = QStringLiteral("#A8ACB4");
    t.muted          = QStringLiteral("#9A9EA8");
    t.disabled       = QStringLiteral("#646872");
    t.on_accent      = QStringLiteral("#FFFFFF");

    BrandColors& br = spec.colors.brand;
    br.primary                = QStringLiteral("#6C88F7");
    br.primary_hover          = QStringLiteral("#8FA5FA");
    br.primary_soft_bg        = QStringLiteral("#2A3458");
    br.primary_soft_border    = QStringLiteral("#4669F0");
    br.primary_soft_text      = QStringLiteral("#C5D1FF");
    br.primary_menu_selected  = QStringLiteral("#2A3458");
    br.primary_action         = QStringLiteral("#4669F0");
    br.primary_action_hover   = QStringLiteral("#3B5CE0");
    br.primary_action_pressed = QStringLiteral("#3150C8");
    br.secondary_action       = s.control;
    br.secondary_action_hover = s.control_hover;

    SemanticColors& sem = spec.colors.semantic;
    sem.accent_info            = QStringLiteral("#93A8FF");
    sem.accent_info_bg         = QStringLiteral("#232B47");
    sem.accent_info_bg_hover   = QStringLiteral("#2A3458");
    sem.raster_active_bg       = QStringLiteral("#2A3458");
    sem.raster_active_border   = QStringLiteral("#4669F0");
    sem.raster_selected_bg     = QStringLiteral("#232B47");
    sem.raster_selected_border = QStringLiteral("#3B5CE0");
    sem.success                = br.primary_action;
    sem.success_hover          = br.primary_action_hover;
    sem.danger                 = QStringLiteral("#FF9087");
    sem.scrollbar_handle       = QStringLiteral("#4A4D55");
    sem.scrollbar_handle_hover = QStringLiteral("#686C77");
    sem.cell_hover_bg          = QStringLiteral("#2B2D31");
    sem.cell_hover_border      = QStringLiteral("#565A64");
    sem.cell_idle_bg           = QStringLiteral("#1E1F22");
    sem.cell_idle_border       = QStringLiteral("#383A40");
    return spec;
}

ThemeSpec ThemePresets::DrawLight() {
    ThemeSpec spec = WithNewShape();
    SurfaceColors& s = spec.colors.surface;
    s.window         = QStringLiteral("#FAFAFB");
    s.panel          = QStringLiteral("#FAFAFB");
    s.dock_body      = QStringLiteral("#FAFAFB");
    s.elevated       = QStringLiteral("#FFFFFF");
    s.control        = QStringLiteral("#ECEEF1");
    s.control_hover  = QStringLiteral("#DFE2E7");
    s.menu_bar_hover = QStringLiteral("#ECEEF1");
    s.disabled       = QStringLiteral("#F3F4F6");
    s.deep           = QStringLiteral("#FFFFFF");
    s.modal          = QStringLiteral("#FAFAFB");
    s.overlay_rgba   = QStringLiteral("rgba(250, 250, 251, 240)");

    BorderColors& b = spec.colors.border;
    b.subtle     = QStringLiteral("#E3E5E9");
    b.standard   = QStringLiteral("#D9DBE0");
    b.control    = QStringLiteral("#CDD0D7");
    b.hover      = QStringLiteral("#A9ADB7");
    b.focus_soft = QStringLiteral("#9DB0F5");
    b.focus      = QStringLiteral("#3557E0");
    b.swatch     = QStringLiteral("#9EA2AC");

    TextColors& t = spec.colors.text;
    t.primary        = QStringLiteral("#1A1C20");
    t.bright         = QStringLiteral("#0E1013");
    t.menu_bar       = QStringLiteral("#33373F");
    t.menu_bar_hover = QStringLiteral("#0E1013");
    t.secondary      = QStringLiteral("#585D67");
    t.muted          = QStringLiteral("#666B76");
    t.disabled       = QStringLiteral("#A0A4AD");
    t.on_accent      = QStringLiteral("#FFFFFF");

    BrandColors& br = spec.colors.brand;
    br.primary                = QStringLiteral("#3557E0");
    br.primary_hover          = QStringLiteral("#2743B8");
    br.primary_soft_bg        = QStringLiteral("#E1E7FF");
    br.primary_soft_border    = QStringLiteral("#9DB0F5");
    br.primary_soft_text      = QStringLiteral("#2743B8");
    br.primary_menu_selected  = QStringLiteral("#E1E7FF");
    br.primary_action         = QStringLiteral("#3557E0");
    br.primary_action_hover   = QStringLiteral("#2B4ACB");
    br.primary_action_pressed = QStringLiteral("#2743B8");
    br.secondary              = QStringLiteral("#9333EA");
    br.secondary_text         = QStringLiteral("#7E22CE");
    br.secondary_soft_bg      = QStringLiteral("#F1E6FD");
    br.secondary_dim_bg       = QStringLiteral("#F8F2FE");
    br.secondary_dim_border   = QStringLiteral("#C79BF2");
    br.secondary_action       = s.control;
    br.secondary_action_hover = s.control_hover;

    SemanticColors& sem = spec.colors.semantic;
    sem.accent_info            = QStringLiteral("#2743B8");
    sem.accent_info_bg         = QStringLiteral("#E1E7FF");
    sem.accent_info_bg_hover   = QStringLiteral("#D3DCFF");
    sem.raster_active_bg       = QStringLiteral("#E1E7FF");
    sem.raster_active_border   = QStringLiteral("#3557E0");
    sem.raster_selected_bg     = QStringLiteral("#EEF1FF");
    sem.raster_selected_border = QStringLiteral("#9DB0F5");
    sem.success                = br.primary_action;
    sem.success_hover          = br.primary_action_hover;
    sem.danger                 = QStringLiteral("#B3261E");
    sem.scrollbar_handle       = QStringLiteral("#C3C6CE");
    sem.scrollbar_handle_hover = QStringLiteral("#9CA0AA");
    sem.cell_hover_bg          = QStringLiteral("#F0F2F6");
    sem.cell_hover_border      = QStringLiteral("#A9ADB7");
    sem.cell_idle_bg           = QStringLiteral("#FFFFFF");
    sem.cell_idle_border       = QStringLiteral("#D9DBE0");
    return spec;
}

const std::vector<ThemePresets::Entry>& ThemePresets::All() {
    static const std::vector<Entry> all{
        {DRAW_UI_TEXT("Draw::UiText", "DRAW escuro"), &DrawDark},
        {DRAW_UI_TEXT("Draw::UiText", "DRAW claro"), &DrawLight},
        {DRAW_UI_TEXT("Draw::UiText", "Soft Graphite"), &SoftGraphite},
    };
    return all;
}

} // namespace Draw
