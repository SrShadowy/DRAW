#pragma once

#include <QRect>
#include <QRegion>

namespace Draw {

// Margem, em pixels de tela, em volta do círculo do pincel: a caneta de 2 px do anel, a
// suavização da borda e o arredondamento da posição do cursor.
inline constexpr int kCursorRingMarginPx = 3;

// A parte da tela que o anel do pincel ocupa dentro do quadrado `ring_bounds` (o de
// CanvasStrokeHandler::CalculateCursorScreenRect): faixas horizontais que acompanham o círculo,
// mais o ponto do centro. Anel pequeno devolve o quadrado.
[[nodiscard]] QRegion CursorRingRegion(const QRect& ring_bounds);

// O retângulo que junta tudo o que um passo do traço muda na tela: o trecho carimbado (`stamped`,
// pode ser vazio), o anel do cursor na posição nova e o da anterior (`last_ring_bounds`, inválido
// se não houve).
[[nodiscard]] QRect StrokeRepaintBounds(const QRect& stamped, const QRect& ring_bounds,
                                        const QRect& last_ring_bounds);

// O mesmo, sem o miolo do círculo quando isso compensa. Com a vista ampliada a tela é redesenhada
// a partir dos ladrilhos com escala e filtro, e isso custa por pixel; com pincel grande e pressão
// leve o carimbo é bem menor que o anel, e o retângulo repintaria o miolo sem nada ter mudado ali.
// Devolve então as faixas dos dois anéis mais o carimbo. Quando isso não reduz a área (anel
// pequeno, ou carimbo do tamanho do anel), devolve o retângulo: recorte de um retângulo só é o
// caminho mais rápido do Qt, inclusive para desenhar o próprio círculo.
[[nodiscard]] QRegion StrokeRepaintRegion(const QRect& stamped, const QRect& ring_bounds,
                                          const QRect& last_ring_bounds);

} // namespace Draw
