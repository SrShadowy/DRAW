#pragma once

#include <QIcon>
#include "tool_palette.hpp"

namespace Draw {

// Ícones das ferramentas Linework (paleta) e da categoria (faixa vertical).
[[nodiscard]] QIcon LineworkToolIcon(ToolId id, int size);
[[nodiscard]] QIcon LineworkCategoryIcon(int size);

} // namespace Draw
