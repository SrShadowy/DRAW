#pragma once

#include <QString>
#include <functional>

class QTabWidget;

namespace Draw {

// Abas num trilho só, repartindo a largura, com a aberta em destaque: as das interfaces por zonas.
void UseSegmentedTabs(QTabWidget& tabs);
// Desfaz: as abas comuns, com o estilo que elas tinham.
void LeaveSegmentedTabs(QTabWidget& tabs, std::function<QString()> own_style);

} // namespace Draw
