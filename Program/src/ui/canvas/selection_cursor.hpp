#pragma once

#include <QCursor>
#include "../../core/selection/selection.hpp"

namespace Draw {

// Regra única de teclas das ferramentas de seleção: Shift adiciona, Ctrl subtrai (Shift vence).
// Usada no clique e no cursor, para os dois nunca divergirem.
[[nodiscard]] SelectionCombineMode CombineModeFromKeys(bool shift_held, bool ctrl_held) noexcept;

// Cursor de mira das ferramentas de seleção; Add/Subtract ganham um selo "+"/"−" ao lado.
[[nodiscard]] QCursor SelectionCursor(SelectionCombineMode mode);

} // namespace Draw
