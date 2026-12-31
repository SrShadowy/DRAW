#pragma once

// Onde um painel arrastado cairia: antes ou depois de outro, em aba com ele, ou numa zona vazia.
// Coordenadas da LiveShell.

#include "interface_spec.hpp"
#include <array>

class QWidget;

namespace Draw::Zones {

class LiveShell;

struct DropTarget {
    enum class Kind {
        None,    // em cima do desenho: fica solto ali
        Zone,    // na zona, na posição `at`
        Beside,  // na janelinha de `neighbour`, antes ou depois dele
        Tab,     // em aba com `neighbour`, no fim
        TabRow,  // entre as abas de uma caixa, antes ou depois da de `neighbour`
        Color    // aba de dentro da Cor, antes ou depois da de `neighbour`
    };
    Kind kind = Kind::None;
    ZoneId zone = ZoneId::Top1;
    int at = -1;
    QString neighbour;
    bool after = false;
    QRect mark;              // a linha de inserção ou a área que recebe
    QRect area;              // a zona ou a janelinha inteira
    QWidget* tab_row = nullptr;   // a fileira de abas debaixo do ponteiro; `mark` fica nas coordenadas dela
};

using ZoneRects = std::array<QRect, kZoneCount>;

// Lugares para as zonas desligadas, no que sobra do desenho; vazio nas ligadas.
[[nodiscard]] ZoneRects VacantSlots(const LiveShell& shell);
// `vacant`: as desligadas que podem receber. As janelinhas estão por cima e respondem primeiro.
[[nodiscard]] DropTarget FindDropTarget(const LiveShell& shell, const ZoneRects& vacant, const QPoint& pos);

} // namespace Draw::Zones
