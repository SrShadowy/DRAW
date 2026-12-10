#include "theme_project_metrics_codec.hpp"
#include "theme_metrics_codec.hpp"
#include "theme_storage.hpp"

#include <array>

namespace Draw::ThemeSchema {

namespace {

inline constexpr std::array<IntMetricEntry<ListMetrics>, 9> kListFields = {{
    {"layer_item_pad_px",     &ListMetrics::layer_item_pad_px,     0, kMaxThemeSpacingPx},
    {"layer_row_margin_h_px", &ListMetrics::layer_row_margin_h_px, 0, kMaxThemeSpacingPx},
    {"layer_row_margin_v_px", &ListMetrics::layer_row_margin_v_px, 0, kMaxThemeSpacingPx},
    {"layer_row_spacing_px",  &ListMetrics::layer_row_spacing_px,  0, kMaxThemeSpacingPx},
    {"layer_tag_width_px",    &ListMetrics::layer_tag_width_px,    1, kMaxThemeDimensionPx},
    {"layer_tag_height_px",   &ListMetrics::layer_tag_height_px,   1, kMaxThemeDimensionPx},
    {"layer_thumb_size_px",   &ListMetrics::layer_thumb_size_px,   1, kMaxThemeDimensionPx},
    {"layer_btn_w_px",        &ListMetrics::layer_btn_w_px,        1, kMaxThemeDimensionPx},
    {"layer_btn_h_px",        &ListMetrics::layer_btn_h_px,        1, kMaxThemeDimensionPx},
}};

inline constexpr std::array<IntMetricEntry<ModalMetrics>, 13> kModalFields = {{
    {"about_margin_h_px",      &ModalMetrics::about_margin_h_px,      0, kMaxThemeSpacingPx},
    {"about_margin_top_px",    &ModalMetrics::about_margin_top_px,    0, kMaxThemeSpacingPx},
    {"about_margin_bottom_px", &ModalMetrics::about_margin_bottom_px, 0, kMaxThemeSpacingPx},
    {"about_spacing_px",       &ModalMetrics::about_spacing_px,       0, kMaxThemeSpacingPx},
    {"sumi_margin_px",         &ModalMetrics::sumi_margin_px,         0, kMaxThemeSpacingPx},
    {"sumi_margin_bottom_px",  &ModalMetrics::sumi_margin_bottom_px,  0, kMaxThemeSpacingPx},
    {"sumi_spacing_px",        &ModalMetrics::sumi_spacing_px,        0, kMaxThemeSpacingPx},
    {"filter_spacing_px",      &ModalMetrics::filter_spacing_px,      0, kMaxThemeSpacingPx},
    {"filter_grid_spacing_px", &ModalMetrics::filter_grid_spacing_px, 0, kMaxThemeSpacingPx},
    {"log_margin_px",          &ModalMetrics::log_margin_px,          0, kMaxThemeSpacingPx},
    {"log_spacing_px",         &ModalMetrics::log_spacing_px,         0, kMaxThemeSpacingPx},
    {"brush_spacing_px",       &ModalMetrics::brush_spacing_px,       0, kMaxThemeSpacingPx},
    {"tip_preview_size_px",    &ModalMetrics::tip_preview_size_px,    1, kMaxThemeDimensionPx},
}};

inline constexpr std::array<IntMetricEntry<PanelMetrics>, 24> kPanelFields = {{
    {"panel_margin_px",        &PanelMetrics::panel_margin_px,        0, kMaxThemeSpacingPx},
    {"panel_spacing_px",       &PanelMetrics::panel_spacing_px,       0, kMaxThemeSpacingPx},
    {"strip_width_px",         &PanelMetrics::strip_width_px,         1, kMaxThemeDimensionPx},
    {"strip_button_size_px",   &PanelMetrics::strip_button_size_px,   1, kMaxThemeDimensionPx},
    {"strip_icon_size_px",     &PanelMetrics::strip_icon_size_px,     1, kMaxThemeDimensionPx},
    {"strip_margin_h_px",      &PanelMetrics::strip_margin_h_px,      0, kMaxThemeSpacingPx},
    {"strip_margin_v_px",      &PanelMetrics::strip_margin_v_px,      0, kMaxThemeSpacingPx},
    {"strip_spacing_px",       &PanelMetrics::strip_spacing_px,       0, kMaxThemeSpacingPx},
    {"brush_grid_height_px",   &PanelMetrics::brush_grid_height_px,   1, kMaxThemeDimensionPx},
    {"brush_grid_margin_px",   &PanelMetrics::brush_grid_margin_px,   0, kMaxThemeSpacingPx},
    {"brush_grid_spacing_px",  &PanelMetrics::brush_grid_spacing_px,  0, kMaxThemeSpacingPx},
    {"brush_cell_height_px",   &PanelMetrics::brush_cell_height_px,   1, kMaxThemeDimensionPx},
    {"size_preset_height_px",  &PanelMetrics::size_preset_height_px,  1, kMaxThemeDimensionPx},
    {"size_preset_spacing_px", &PanelMetrics::size_preset_spacing_px, 0, kMaxThemeSpacingPx},
    {"nudge_btn_w_px",         &PanelMetrics::nudge_btn_w_px,         1, kMaxThemeDimensionPx},
    {"nudge_btn_h_px",         &PanelMetrics::nudge_btn_h_px,         1, kMaxThemeDimensionPx},
    {"launcher_height_px",     &PanelMetrics::launcher_height_px,     1, kMaxThemeDimensionPx},
    {"launcher_margin_h_px",   &PanelMetrics::launcher_margin_h_px,   0, kMaxThemeSpacingPx},
    {"launcher_margin_v_px",   &PanelMetrics::launcher_margin_v_px,   0, kMaxThemeSpacingPx},
    {"launcher_spacing_px",    &PanelMetrics::launcher_spacing_px,    0, kMaxThemeSpacingPx},
    {"quickbar_height_px",     &PanelMetrics::quickbar_height_px,     1, kMaxThemeDimensionPx},
    {"quickbar_margin_h_px",   &PanelMetrics::quickbar_margin_h_px,   0, kMaxThemeSpacingPx},
    {"quickbar_margin_v_px",   &PanelMetrics::quickbar_margin_v_px,   0, kMaxThemeSpacingPx},
    {"quickbar_spacing_px",    &PanelMetrics::quickbar_spacing_px,    0, kMaxThemeSpacingPx},
}};

} // namespace

void SerializeProjectMetrics(const ThemeMetrics& m, QJsonObject& out_obj) {
    out_obj.insert(QStringLiteral("list"),  EncodeIntGroup(m.list,  kListFields));
    out_obj.insert(QStringLiteral("modal"), EncodeIntGroup(m.modal, kModalFields));
    out_obj.insert(QStringLiteral("panel"), EncodeIntGroup(m.panel, kPanelFields));
}

bool DeserializeProjectMetrics(
    const QJsonObject& obj,
    ThemeMetrics& m,
    QString& out_error) {
    return DecodeIntGroup(obj, "list",  "metrics.list",  kListFields,  m.list,  out_error) &&
           DecodeIntGroup(obj, "modal", "metrics.modal", kModalFields, m.modal, out_error) &&
           DecodeIntGroup(obj, "panel", "metrics.panel", kPanelFields, m.panel, out_error);
}

} // namespace Draw::ThemeSchema
