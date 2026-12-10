#include "theme_palette_codec.hpp"
#include "theme_schema_validation.hpp"

#include <array>
#include <vector>

namespace Draw::ThemeSchema {

namespace {

template <typename Group>
struct ColorFieldEntry {
    const char* key;
    QString Group::* member;
};

template <typename Group, std::size_t N>
[[nodiscard]] QJsonObject EncodeColorGroup(
    const Group& group,
    const std::array<ColorFieldEntry<Group>, N>& fields) {
    QJsonObject obj;
    for (const auto& entry : fields) {
        obj.insert(QLatin1String(entry.key), group.*(entry.member));
    }
    return obj;
}

template <typename Group, std::size_t N>
[[nodiscard]] bool DecodeColorGroup(
    const QJsonObject& parent,
    const char* section_key,
    std::string_view context_path,
    const std::array<ColorFieldEntry<Group>, N>& fields,
    Group& target,
    QString& out_error) {
    QJsonObject group_obj;
    bool present = false;
    if (!ReadSectionObject(parent, section_key, "colors", group_obj, present, out_error)) {
        return false;
    }
    if (!present) {
        return true;
    }

    std::vector<QString> allowed;
    allowed.reserve(N);
    for (const auto& entry : fields) {
        allowed.push_back(QLatin1String(entry.key));
    }
    if (!RejectUnknownKeyList(group_obj, allowed, context_path, out_error)) {
        return false;
    }

    for (const auto& entry : fields) {
        if (!ReadColorField(group_obj, entry.key, context_path, target.*(entry.member), out_error)) {
            return false;
        }
    }
    return true;
}

inline constexpr std::array<ColorFieldEntry<SurfaceColors>, 11> kSurfaceFields = {{
    {"window",         &SurfaceColors::window},
    {"panel",          &SurfaceColors::panel},
    {"dock_body",      &SurfaceColors::dock_body},
    {"elevated",       &SurfaceColors::elevated},
    {"control",        &SurfaceColors::control},
    {"control_hover",  &SurfaceColors::control_hover},
    {"menu_bar_hover", &SurfaceColors::menu_bar_hover},
    {"disabled",       &SurfaceColors::disabled},
    {"deep",           &SurfaceColors::deep},
    {"modal",          &SurfaceColors::modal},
    {"overlay_rgba",   &SurfaceColors::overlay_rgba},
}};

inline constexpr std::array<ColorFieldEntry<BorderColors>, 7> kBorderFields = {{
    {"subtle",     &BorderColors::subtle},
    {"standard",   &BorderColors::standard},
    {"control",    &BorderColors::control},
    {"hover",      &BorderColors::hover},
    {"focus_soft", &BorderColors::focus_soft},
    {"focus",      &BorderColors::focus},
    {"swatch",     &BorderColors::swatch},
}};

inline constexpr std::array<ColorFieldEntry<TextColors>, 8> kTextFields = {{
    {"primary",        &TextColors::primary},
    {"bright",         &TextColors::bright},
    {"menu_bar",       &TextColors::menu_bar},
    {"menu_bar_hover", &TextColors::menu_bar_hover},
    {"secondary",      &TextColors::secondary},
    {"muted",          &TextColors::muted},
    {"disabled",       &TextColors::disabled},
    {"on_accent",      &TextColors::on_accent},
}};

inline constexpr std::array<ColorFieldEntry<BrandColors>, 16> kBrandFields = {{
    {"primary",                &BrandColors::primary},
    {"primary_hover",          &BrandColors::primary_hover},
    {"primary_soft_bg",        &BrandColors::primary_soft_bg},
    {"primary_soft_border",    &BrandColors::primary_soft_border},
    {"primary_soft_text",      &BrandColors::primary_soft_text},
    {"primary_menu_selected",  &BrandColors::primary_menu_selected},
    {"primary_action",         &BrandColors::primary_action},
    {"primary_action_hover",   &BrandColors::primary_action_hover},
    {"primary_action_pressed", &BrandColors::primary_action_pressed},
    {"secondary",              &BrandColors::secondary},
    {"secondary_text",         &BrandColors::secondary_text},
    {"secondary_soft_bg",      &BrandColors::secondary_soft_bg},
    {"secondary_dim_bg",       &BrandColors::secondary_dim_bg},
    {"secondary_dim_border",   &BrandColors::secondary_dim_border},
    {"secondary_action",       &BrandColors::secondary_action},
    {"secondary_action_hover", &BrandColors::secondary_action_hover},
}};

inline constexpr std::array<ColorFieldEntry<SemanticColors>, 17> kSemanticFields = {{
    {"accent_info",            &SemanticColors::accent_info},
    {"accent_info_bg",         &SemanticColors::accent_info_bg},
    {"accent_info_bg_hover",   &SemanticColors::accent_info_bg_hover},
    {"raster_active_bg",       &SemanticColors::raster_active_bg},
    {"raster_active_border",   &SemanticColors::raster_active_border},
    {"raster_selected_bg",     &SemanticColors::raster_selected_bg},
    {"raster_selected_border", &SemanticColors::raster_selected_border},
    {"success",                &SemanticColors::success},
    {"success_hover",          &SemanticColors::success_hover},
    {"confirm",                &SemanticColors::confirm},
    {"danger",                 &SemanticColors::danger},
    {"scrollbar_handle",       &SemanticColors::scrollbar_handle},
    {"scrollbar_handle_hover", &SemanticColors::scrollbar_handle_hover},
    {"cell_hover_bg",          &SemanticColors::cell_hover_bg},
    {"cell_hover_border",      &SemanticColors::cell_hover_border},
    {"cell_idle_bg",           &SemanticColors::cell_idle_bg},
    {"cell_idle_border",       &SemanticColors::cell_idle_border},
}};

} // namespace

QJsonObject SerializePalette(const ThemePalette& palette) {
    QJsonObject obj;
    obj.insert(QStringLiteral("surface"),  EncodeColorGroup(palette.surface,  kSurfaceFields));
    obj.insert(QStringLiteral("border"),   EncodeColorGroup(palette.border,   kBorderFields));
    obj.insert(QStringLiteral("text"),     EncodeColorGroup(palette.text,     kTextFields));
    obj.insert(QStringLiteral("brand"),    EncodeColorGroup(palette.brand,    kBrandFields));
    obj.insert(QStringLiteral("semantic"), EncodeColorGroup(palette.semantic, kSemanticFields));
    return obj;
}

bool DeserializePalette(
    const QJsonObject& obj,
    ThemePalette& out_palette,
    QString& out_error) {
    if (!RejectUnknownKeys(obj, {"surface", "border", "text", "brand", "semantic"}, "colors", out_error)) {
        return false;
    }

    return DecodeColorGroup(obj, "surface",  "colors.surface",  kSurfaceFields,  out_palette.surface,  out_error) &&
           DecodeColorGroup(obj, "border",   "colors.border",   kBorderFields,   out_palette.border,   out_error) &&
           DecodeColorGroup(obj, "text",     "colors.text",     kTextFields,     out_palette.text,     out_error) &&
           DecodeColorGroup(obj, "brand",    "colors.brand",    kBrandFields,    out_palette.brand,    out_error) &&
           DecodeColorGroup(obj, "semantic", "colors.semantic", kSemanticFields, out_palette.semantic, out_error);
}

} // namespace Draw::ThemeSchema
