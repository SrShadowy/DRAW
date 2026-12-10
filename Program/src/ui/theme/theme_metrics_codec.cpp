#include "theme_metrics_codec.hpp"
#include "theme_project_metrics_codec.hpp"
#include "theme_schema_validation.hpp"
#include "theme_storage.hpp"

#include <array>
#include <vector>

namespace Draw::ThemeSchema {

namespace {

template <typename Group>
struct DoubleMetricEntry {
    const char* key;
    double Group::* member;
    double min_val;
    double max_val;
};

template <typename Group>
struct StringMetricEntry {
    const char* key;
    QString Group::* member;
};

inline constexpr std::array<StringMetricEntry<TypographyMetrics>, 2> kTypographyStringFields = {{
    {"ui_font_family",   &TypographyMetrics::ui_font_family},
    {"mono_font_family", &TypographyMetrics::mono_font_family},
}};

inline constexpr std::array<IntMetricEntry<TypographyMetrics>, 6> kTypographyIntFields = {{
    {"base_font_px",     &TypographyMetrics::base_font_px,     kMinThemeFontPx, kMaxThemeFontPx},
    {"small_font_px",    &TypographyMetrics::small_font_px,    kMinThemeFontPx, kMaxThemeFontPx},
    {"micro_font_px",    &TypographyMetrics::micro_font_px,    kMinThemeFontPx, kMaxThemeFontPx},
    {"subtitle_font_px", &TypographyMetrics::subtitle_font_px, kMinThemeFontPx, kMaxThemeFontPx},
    {"title_font_px",    &TypographyMetrics::title_font_px,    kMinThemeFontPx, kMaxThemeFontPx},
    {"hero_font_px",     &TypographyMetrics::hero_font_px,     kMinThemeFontPx, kMaxThemeFontPx},
}};

inline constexpr std::array<DoubleMetricEntry<TypographyMetrics>, 3> kTypographyDoubleFields = {{
    {"preset_font_pt",      &TypographyMetrics::preset_font_pt,      kMinThemePresetFontPt, kMaxThemePresetFontPt},
    {"body_line_height",    &TypographyMetrics::body_line_height,    kMinThemeLineHeight,   kMaxThemeLineHeight},
    {"compact_line_height", &TypographyMetrics::compact_line_height, kMinThemeLineHeight,   kMaxThemeLineHeight},
}};

inline constexpr std::array<IntMetricEntry<ShapeMetrics>, 6> kShapeIntFields = {{
    {"border_thin_px",  &ShapeMetrics::border_thin_px,  0, kMaxThemeSpacingPx},
    {"border_focus_px", &ShapeMetrics::border_focus_px, 0, kMaxThemeSpacingPx},
    {"radius_xs_px",    &ShapeMetrics::radius_xs_px,    0, kMaxThemeSpacingPx},
    {"radius_sm_px",    &ShapeMetrics::radius_sm_px,    0, kMaxThemeSpacingPx},
    {"radius_md_px",    &ShapeMetrics::radius_md_px,    0, kMaxThemeSpacingPx},
    {"radius_lg_px",    &ShapeMetrics::radius_lg_px,    0, kMaxThemeSpacingPx},
}};

inline constexpr DoubleMetricEntry<ShapeMetrics> kShapeBorderActiveField = {
    "border_active_px", &ShapeMetrics::border_active_px, kMinThemeBorderPx, kMaxThemeBorderPx
};

inline constexpr std::array<IntMetricEntry<MenuMetrics>, 16> kMenuFields = {{
    {"bar_pad_v_px",             &MenuMetrics::bar_pad_v_px,             0,               kMaxThemeSpacingPx},
    {"bar_pad_h_px",             &MenuMetrics::bar_pad_h_px,             0,               kMaxThemeSpacingPx},
    {"bar_item_pad_v_px",        &MenuMetrics::bar_item_pad_v_px,        0,               kMaxThemeSpacingPx},
    {"bar_item_pad_h_px",        &MenuMetrics::bar_item_pad_h_px,        0,               kMaxThemeSpacingPx},
    {"popup_pad_px",             &MenuMetrics::popup_pad_px,             0,               kMaxThemeSpacingPx},
    {"popup_item_pad_top_px",    &MenuMetrics::popup_item_pad_top_px,    0,               kMaxThemeSpacingPx},
    {"popup_item_pad_right_px",  &MenuMetrics::popup_item_pad_right_px,  0,               kMaxThemeSpacingPx},
    {"popup_item_pad_bottom_px", &MenuMetrics::popup_item_pad_bottom_px, 0,               kMaxThemeSpacingPx},
    {"popup_item_pad_left_px",   &MenuMetrics::popup_item_pad_left_px,   0,               kMaxThemeSpacingPx},
    {"separator_height_px",      &MenuMetrics::separator_height_px,      1,               kMaxThemeSpacingPx},
    {"separator_margin_v_px",    &MenuMetrics::separator_margin_v_px,    0,               kMaxThemeSpacingPx},
    {"separator_margin_h_px",    &MenuMetrics::separator_margin_h_px,    0,               kMaxThemeSpacingPx},
    {"drop_menu_pad_px",         &MenuMetrics::drop_menu_pad_px,         0,               kMaxThemeSpacingPx},
    {"drop_menu_item_pad_v_px",  &MenuMetrics::drop_menu_item_pad_v_px,  0,               kMaxThemeSpacingPx},
    {"drop_menu_item_pad_h_px",  &MenuMetrics::drop_menu_item_pad_h_px,  0,               kMaxThemeSpacingPx},
    {"drop_menu_font_px",        &MenuMetrics::drop_menu_font_px,        kMinThemeFontPx, kMaxThemeFontPx},
}};

inline constexpr std::array<IntMetricEntry<DockMetrics>, 2> kDockFields = {{
    {"title_pad_v_px", &DockMetrics::title_pad_v_px, 0, kMaxThemeSpacingPx},
    {"title_pad_h_px", &DockMetrics::title_pad_h_px, 0, kMaxThemeSpacingPx},
}};

inline constexpr std::array<IntMetricEntry<ButtonMetrics>, 12> kButtonFields = {{
    {"pad_v_px",          &ButtonMetrics::pad_v_px,          0, kMaxThemeSpacingPx},
    {"pad_h_px",          &ButtonMetrics::pad_h_px,          0, kMaxThemeSpacingPx},
    {"compact_pad_v_px",  &ButtonMetrics::compact_pad_v_px,  0, kMaxThemeSpacingPx},
    {"compact_pad_h_px",  &ButtonMetrics::compact_pad_h_px,  0, kMaxThemeSpacingPx},
    {"modal_pad_v_px",    &ButtonMetrics::modal_pad_v_px,    0, kMaxThemeSpacingPx},
    {"modal_pad_h_px",    &ButtonMetrics::modal_pad_h_px,    0, kMaxThemeSpacingPx},
    {"filter_pad_v_px",   &ButtonMetrics::filter_pad_v_px,   0, kMaxThemeSpacingPx},
    {"filter_pad_h_px",   &ButtonMetrics::filter_pad_h_px,   0, kMaxThemeSpacingPx},
    {"launcher_pad_v_px", &ButtonMetrics::launcher_pad_v_px, 0, kMaxThemeSpacingPx},
    {"launcher_pad_h_px", &ButtonMetrics::launcher_pad_h_px, 0, kMaxThemeSpacingPx},
    {"badge_pad_v_px",    &ButtonMetrics::badge_pad_v_px,    0, kMaxThemeSpacingPx},
    {"badge_pad_h_px",    &ButtonMetrics::badge_pad_h_px,    0, kMaxThemeSpacingPx},
}};

inline constexpr std::array<IntMetricEntry<InputMetrics>, 13> kInputFields = {{
    {"combo_pad_v_px",       &InputMetrics::combo_pad_v_px,       0, kMaxThemeSpacingPx},
    {"combo_pad_h_px",       &InputMetrics::combo_pad_h_px,       0, kMaxThemeSpacingPx},
    {"combo_dropdown_w_px",  &InputMetrics::combo_dropdown_w_px,  1, kMaxThemeDimensionPx},
    {"combo_popup_pad_px",   &InputMetrics::combo_popup_pad_px,   0, kMaxThemeSpacingPx},
    {"line_pad_v_px",        &InputMetrics::line_pad_v_px,        0, kMaxThemeSpacingPx},
    {"line_pad_h_px",        &InputMetrics::line_pad_h_px,        0, kMaxThemeSpacingPx},
    {"search_pad_v_px",      &InputMetrics::search_pad_v_px,      0, kMaxThemeSpacingPx},
    {"search_pad_h_px",      &InputMetrics::search_pad_h_px,      0, kMaxThemeSpacingPx},
    {"editor_pad_px",        &InputMetrics::editor_pad_px,        0, kMaxThemeSpacingPx},
    {"group_margin_top_px",  &InputMetrics::group_margin_top_px,  0, kMaxThemeSpacingPx},
    {"group_pad_top_px",     &InputMetrics::group_pad_top_px,     0, kMaxThemeSpacingPx},
    {"group_title_left_px",  &InputMetrics::group_title_left_px,  0, kMaxThemeSpacingPx},
    {"group_title_pad_h_px", &InputMetrics::group_title_pad_h_px, 0, kMaxThemeSpacingPx},
}};

inline constexpr std::array<IntMetricEntry<SliderMetrics>, 8> kSliderFields = {{
    {"groove_height_px",         &SliderMetrics::groove_height_px,         1,                       kMaxThemeDimensionPx},
    {"groove_radius_px",         &SliderMetrics::groove_radius_px,         0,                       kMaxThemeSpacingPx},
    {"handle_size_px",           &SliderMetrics::handle_size_px,           1,                       kMaxThemeDimensionPx},
    {"handle_radius_px",         &SliderMetrics::handle_radius_px,         0,                       kMaxThemeSpacingPx},
    {"handle_margin_v_px",       &SliderMetrics::handle_margin_v_px,       kMinThemeSignedMarginPx, kMaxThemeSignedMarginPx},
    {"filter_handle_size_px",    &SliderMetrics::filter_handle_size_px,    1,                       kMaxThemeDimensionPx},
    {"filter_handle_radius_px",  &SliderMetrics::filter_handle_radius_px,  0,                       kMaxThemeSpacingPx},
    {"filter_handle_margin_v_px", &SliderMetrics::filter_handle_margin_v_px, kMinThemeSignedMarginPx, kMaxThemeSignedMarginPx},
}};

inline constexpr std::array<IntMetricEntry<TabMetrics>, 6> kTabFields = {{
    {"pad_v_px",               &TabMetrics::pad_v_px,               0, kMaxThemeSpacingPx},
    {"pad_h_px",               &TabMetrics::pad_h_px,               0, kMaxThemeSpacingPx},
    {"margin_right_px",        &TabMetrics::margin_right_px,        0, kMaxThemeSpacingPx},
    {"selected_top_border_px", &TabMetrics::selected_top_border_px, 0, kMaxThemeSpacingPx},
    {"compact_pad_v_px",       &TabMetrics::compact_pad_v_px,       0, kMaxThemeSpacingPx},
    {"compact_pad_h_px",       &TabMetrics::compact_pad_h_px,       0, kMaxThemeSpacingPx},
}};

inline constexpr std::array<IntMetricEntry<StatusBarMetrics>, 2> kStatusBarFields = {{
    {"label_pad_v_px", &StatusBarMetrics::label_pad_v_px, 0, kMaxThemeSpacingPx},
    {"label_pad_h_px", &StatusBarMetrics::label_pad_h_px, 0, kMaxThemeSpacingPx},
}};

inline constexpr std::array<IntMetricEntry<ScrollBarMetrics>, 4> kScrollBarFields = {{
    {"thickness_px",              &ScrollBarMetrics::thickness_px,              1, kMaxThemeDimensionPx},
    {"handle_min_len_px",         &ScrollBarMetrics::handle_min_len_px,         1, kMaxThemeDimensionPx},
    {"handle_radius_px",          &ScrollBarMetrics::handle_radius_px,          0, kMaxThemeSpacingPx},
    {"compact_handle_min_len_px", &ScrollBarMetrics::compact_handle_min_len_px, 1, kMaxThemeDimensionPx},
}};

inline constexpr std::array<IntMetricEntry<TooltipMetrics>, 2> kTooltipFields = {{
    {"pad_v_px", &TooltipMetrics::pad_v_px, 0, kMaxThemeSpacingPx},
    {"pad_h_px", &TooltipMetrics::pad_h_px, 0, kMaxThemeSpacingPx},
}};

[[nodiscard]] QJsonObject SerializeTypography(const TypographyMetrics& ty) {
    QJsonObject obj = EncodeIntGroup(ty, kTypographyIntFields);
    for (const auto& entry : kTypographyStringFields) {
        obj.insert(QLatin1String(entry.key), ty.*(entry.member));
    }
    for (const auto& entry : kTypographyDoubleFields) {
        obj.insert(QLatin1String(entry.key), ty.*(entry.member));
    }
    return obj;
}

[[nodiscard]] bool DeserializeTypography(
    const QJsonObject& parent,
    TypographyMetrics& ty,
    QString& out_error) {
    QJsonObject obj;
    bool present = false;
    if (!ReadSectionObject(parent, "typography", "metrics", obj, present, out_error)) {
        return false;
    }
    if (!present) {
        return true;
    }

    std::vector<QString> allowed;
    allowed.reserve(kTypographyStringFields.size() + kTypographyIntFields.size() + kTypographyDoubleFields.size());
    for (const auto& f : kTypographyStringFields) {
        allowed.push_back(QLatin1String(f.key));
    }
    for (const auto& f : kTypographyIntFields) {
        allowed.push_back(QLatin1String(f.key));
    }
    for (const auto& f : kTypographyDoubleFields) {
        allowed.push_back(QLatin1String(f.key));
    }
    if (!RejectUnknownKeyList(obj, allowed, "metrics.typography", out_error)) {
        return false;
    }

    for (const auto& f : kTypographyStringFields) {
        if (!ReadStringField(obj, f.key, "metrics.typography", ty.*(f.member), out_error)) {
            return false;
        }
    }
    for (const auto& f : kTypographyIntFields) {
        if (!ReadIntField(obj, f.key, f.min_val, f.max_val, "metrics.typography", ty.*(f.member), out_error)) {
            return false;
        }
    }
    for (const auto& f : kTypographyDoubleFields) {
        if (!ReadDoubleField(obj, f.key, f.min_val, f.max_val, "metrics.typography", ty.*(f.member), out_error)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] QJsonObject SerializeShape(const ShapeMetrics& sh) {
    QJsonObject obj = EncodeIntGroup(sh, kShapeIntFields);
    obj.insert(QLatin1String(kShapeBorderActiveField.key), sh.*(kShapeBorderActiveField.member));
    return obj;
}

[[nodiscard]] bool DeserializeShape(
    const QJsonObject& parent,
    ShapeMetrics& sh,
    QString& out_error) {
    QJsonObject obj;
    bool present = false;
    if (!ReadSectionObject(parent, "shape", "metrics", obj, present, out_error)) {
        return false;
    }
    if (!present) {
        return true;
    }

    std::vector<QString> allowed;
    allowed.reserve(kShapeIntFields.size() + 1);
    for (const auto& f : kShapeIntFields) {
        allowed.push_back(QLatin1String(f.key));
    }
    allowed.push_back(QLatin1String(kShapeBorderActiveField.key));
    if (!RejectUnknownKeyList(obj, allowed, "metrics.shape", out_error)) {
        return false;
    }

    for (const auto& f : kShapeIntFields) {
        if (!ReadIntField(obj, f.key, f.min_val, f.max_val, "metrics.shape", sh.*(f.member), out_error)) {
            return false;
        }
    }
    return ReadDoubleField(
        obj, kShapeBorderActiveField.key, kShapeBorderActiveField.min_val,
        kShapeBorderActiveField.max_val, "metrics.shape",
        sh.*(kShapeBorderActiveField.member), out_error);
}

} // namespace

QJsonObject SerializeMetrics(const ThemeMetrics& m) {
    QJsonObject obj;
    obj.insert(QStringLiteral("typography"), SerializeTypography(m.typography));
    obj.insert(QStringLiteral("shape"),      SerializeShape(m.shape));
    obj.insert(QStringLiteral("menu"),       EncodeIntGroup(m.menu,      kMenuFields));
    obj.insert(QStringLiteral("dock"),       EncodeIntGroup(m.dock,      kDockFields));
    obj.insert(QStringLiteral("button"),     EncodeIntGroup(m.button,    kButtonFields));
    obj.insert(QStringLiteral("input"),      EncodeIntGroup(m.input,     kInputFields));
    obj.insert(QStringLiteral("slider"),     EncodeIntGroup(m.slider,    kSliderFields));
    obj.insert(QStringLiteral("tab"),        EncodeIntGroup(m.tab,       kTabFields));
    obj.insert(QStringLiteral("statusbar"),  EncodeIntGroup(m.statusbar, kStatusBarFields));
    obj.insert(QStringLiteral("scrollbar"),  EncodeIntGroup(m.scrollbar, kScrollBarFields));
    obj.insert(QStringLiteral("tooltip"),    EncodeIntGroup(m.tooltip,   kTooltipFields));
    SerializeProjectMetrics(m, obj);
    return obj;
}

bool DeserializeMetrics(
    const QJsonObject& obj,
    ThemeMetrics& m,
    QString& out_error) {
    if (!RejectUnknownKeys(
            obj,
            {"typography", "shape", "menu", "dock", "button", "input", "slider",
             "tab", "statusbar", "scrollbar", "list", "tooltip", "modal", "panel"},
            "metrics",
            out_error)) {
        return false;
    }

    return DeserializeTypography(obj, m.typography, out_error) &&
           DeserializeShape(obj, m.shape, out_error) &&
           DecodeIntGroup(obj, "menu",      "metrics.menu",      kMenuFields,      m.menu,      out_error) &&
           DecodeIntGroup(obj, "dock",      "metrics.dock",      kDockFields,      m.dock,      out_error) &&
           DecodeIntGroup(obj, "button",    "metrics.button",    kButtonFields,    m.button,    out_error) &&
           DecodeIntGroup(obj, "input",     "metrics.input",     kInputFields,     m.input,     out_error) &&
           DecodeIntGroup(obj, "slider",    "metrics.slider",    kSliderFields,    m.slider,    out_error) &&
           DecodeIntGroup(obj, "tab",       "metrics.tab",       kTabFields,       m.tab,       out_error) &&
           DecodeIntGroup(obj, "statusbar", "metrics.statusbar", kStatusBarFields, m.statusbar, out_error) &&
           DecodeIntGroup(obj, "scrollbar", "metrics.scrollbar", kScrollBarFields, m.scrollbar, out_error) &&
           DecodeIntGroup(obj, "tooltip",   "metrics.tooltip",   kTooltipFields,   m.tooltip,   out_error) &&
           DeserializeProjectMetrics(obj, m, out_error);
}

std::vector<QString> DecimalMetricPaths() {
    std::vector<QString> paths;
    for (const auto& entry : kTypographyDoubleFields) {
        paths.push_back(QStringLiteral("metrics.typography.") + QLatin1String(entry.key));
    }
    paths.push_back(QStringLiteral("metrics.shape.") + QLatin1String(kShapeBorderActiveField.key));
    return paths;
}

} // namespace Draw::ThemeSchema
