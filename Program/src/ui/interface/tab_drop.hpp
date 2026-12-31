#pragma once

// Soltar entre abas: trocar a ordem dos nomes de uma caixa ou das abas da Cor, e devolver à Cor o que
// saiu dela. Vale também dentro de uma janela separada, que o drop_map não alcança.

#include "drop_map.hpp"

namespace Draw::Zones {

// `found` é o alvo que o drop_map achou em `pos` (da LiveShell). Volta ele mesmo quando não há aba ali.
[[nodiscard]] DropTarget AimAtTabs(const LiveShell& shell, const QWidget& grip, const QStringList& pieces,
                                   const QPoint& pos, DropTarget found);

} // namespace Draw::Zones
