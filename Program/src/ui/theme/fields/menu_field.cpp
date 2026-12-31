#include "menu_field.hpp"
#include "../live_theme.hpp"
#include "../theme_storage.hpp"

namespace Draw::ThemeFields {

namespace {

// Somado às medidas do tema, que o editor continua podendo mudar.
constexpr int kRoomyPopupPadPx = 2;
constexpr int kRoomyItemPadPx = 1;
constexpr int kIconGapPx = 8;
constexpr int kItemLinePx = 18;   // com ou sem ícone, a mesma altura

QString RoomyMenuRules(const ThemeSpec& spec) {
    const auto& m = spec.metrics.menu;
    return QString(
        "QMenu { padding: %1px; }\n"
        "QMenu::item { padding-top: %2px; padding-bottom: %3px; min-height: %6px; }\n"
        "QMenu::item:disabled { background: transparent; color: %4; }\n"
        "QMenu::icon { padding-left: %5px; }\n"
    ).arg(QString::number(m.popup_pad_px + kRoomyPopupPadPx),
          QString::number(m.popup_item_pad_top_px + kRoomyItemPadPx),
          QString::number(m.popup_item_pad_bottom_px + kRoomyItemPadPx),
          spec.colors.text.disabled,
          QString::number(kIconGapPx),
          QString::number(kItemLinePx));
}

} // namespace

bool HasRoomyMenus(const ThemeSpec& spec) {
    return !SameTheme(spec, ThemePresets::SoftGraphite());
}

QString BuildMenuStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& m = spec.metrics.menu;
    const auto& sh = spec.metrics.shape;

    const QString menu_bar_rule = QString(
        "/* Menu Bar */\n"
        "QMenuBar {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border-bottom: %3px solid %4;\n"
        "    padding: %5px %6px;\n"
        "}\n"
        "QMenuBar::item {\n"
        "    background: transparent;\n"
        "    padding: %7px %8px;\n"
        "    border-radius: %9px;\n"
        "}\n"
    ).arg(c.surface.window,
          c.text.menu_bar,
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(m.bar_pad_v_px),
          QString::number(m.bar_pad_h_px),
          QString::number(m.bar_item_pad_v_px),
          QString::number(m.bar_item_pad_h_px),
          QString::number(sh.radius_md_px));

    const QString menu_bar_selected = QString(
        "QMenuBar::item:selected {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "}\n"
    ).arg(c.surface.menu_bar_hover, c.text.menu_bar_hover);

    const QString menu_popup = QString(
        "QMenu {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px;\n"
        "}\n"
    ).arg(c.surface.elevated,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.standard,
          QString::number(sh.radius_lg_px),
          QString::number(m.popup_pad_px));

    const QString menu_items = QString(
        "QMenu::item {\n"
        "    padding: %1px %2px %3px %4px;\n"
        "    border-radius: %5px;\n"
        "}\n"
        "QMenu::item:selected {\n"
        "    background: %6;\n"
        "    color: %7;\n"
        "}\n"
    ).arg(QString::number(m.popup_item_pad_top_px),
          QString::number(m.popup_item_pad_right_px),
          QString::number(m.popup_item_pad_bottom_px),
          QString::number(m.popup_item_pad_left_px),
          QString::number(sh.radius_md_px),
          c.brand.primary_menu_selected,
          LiveTheme::TextOnSoftFill(spec));

    const QString separator_rule = QString(
        "QMenu::separator {\n"
        "    height: %1px;\n"
        "    background: %2;\n"
        "    margin: %3px %4px;\n"
        "}\n"
    ).arg(QString::number(m.separator_height_px),
          c.border.standard,
          QString::number(m.separator_margin_v_px),
          QString::number(m.separator_margin_h_px));

    return menu_bar_rule + menu_bar_selected + menu_popup + menu_items + separator_rule +
           (HasRoomyMenus(spec) ? RoomyMenuRules(spec) : QString());
}

QString BuildContextMenuStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;
    const auto& ty = spec.metrics.typography;
    const auto& m = spec.metrics.menu;

    return QString(
        "QMenu {\n"
        "    background: %1;\n"
        "    border: %2px solid %3;\n"
        "    color: %4;\n"
        "    border-radius: %5px;\n"
        "    padding: %6px;\n"
        "    font-size: %7px;\n"
        "}\n"
        "QMenu::item:selected {\n"
        "    background: %8;\n"
        "    color: %9;\n"
        "}\n"
    ).arg(c.surface.elevated,
          QString::number(sh.border_thin_px),
          c.border.standard,
          c.text.primary,
          QString::number(sh.radius_md_px),
          QString::number(m.popup_pad_px),
          QString::number(ty.base_font_px),
          c.brand.primary_menu_selected,
          LiveTheme::TextOnSoftFill(spec));
}

} // namespace Draw::ThemeFields
