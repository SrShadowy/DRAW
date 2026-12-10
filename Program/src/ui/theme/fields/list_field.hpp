#pragma once

#include "../theme_spec.hpp"
#include <QString>

namespace Draw::ThemeFields {

/// Constrói as regras QSS para QListWidget, QListView, QTreeWidget e QTreeView.
[[nodiscard]] QString BuildListStyle(const ThemeSpec& spec);

} // namespace Draw::ThemeFields
