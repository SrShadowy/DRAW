#pragma once

#include "reference_board.hpp"

namespace Draw {

inline constexpr double kReferenceArrangeGap = 24;

// Põe as imagens retas, em fileiras de mesma largura, para caberem numa vista com a proporção
// `view_aspect` (largura ÷ altura). Mantém a ordem em que elas já estavam na tela; arrumar de novo não
// muda nada.
void ArrangeReferences(ReferenceBoard& board, double view_aspect);

} // namespace Draw
