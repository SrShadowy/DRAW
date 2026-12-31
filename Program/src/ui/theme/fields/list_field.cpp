#include "list_field.hpp"
#include "../live_theme.hpp"

namespace Draw::ThemeFields {

QString BuildListStyle(const ThemeSpec& spec) {
    const auto& c = spec.colors;
    const auto& sh = spec.metrics.shape;

    return QString(
        "/* Lists & Layer Trees */\n"
        "QListWidget, QListView,\n"
        "QTreeWidget, QTreeView {\n"
        "    background: %1;\n"
        "    color: %2;\n"
        "    border: %3px solid %4;\n"
        "    border-radius: %5px;\n"
        "    selection-background-color: %6;\n"
        "}\n"
        "QListWidget::item:selected,\n"
        "QTreeView::item:selected {\n"
        "    background: %6;\n"
        "    color: %7;\n"
        "}\n"
    ).arg(c.surface.panel,
          c.text.primary,
          QString::number(sh.border_thin_px),
          c.border.subtle,
          QString::number(sh.radius_md_px),
          c.brand.primary_soft_bg,
          LiveTheme::TextOnSoftFill(spec));
}

} // namespace Draw::ThemeFields
