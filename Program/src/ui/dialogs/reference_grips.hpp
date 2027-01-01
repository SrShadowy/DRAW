#pragma once

#include "reference_board.hpp"
#include <array>

class QPainter;

namespace Draw {

// Os puxadores da imagem selecionada: quatro cantos que esticam e uma bolinha que gira. Ficam do
// mesmo tamanho na tela em qualquer zoom.
struct ReferenceGrips {
    enum class Kind { None, Corner, Turn };
    struct Hit {
        Kind kind = Kind::None;
        size_t corner = 0;
    };
    static constexpr size_t kCorners = 4;

    std::array<QPointF, kCorners> corners;   // em ordem, dando a volta na imagem
    QPointF turn;

    [[nodiscard]] Hit At(const QPointF& view_pos) const;
    void Paint(QPainter& painter) const;
};

// Canto `corner` do item, em coordenadas do quadro.
[[nodiscard]] QPointF ReferenceCorner(const ReferenceBoard::Item& item, size_t corner);
// Giro de quem arrasta a bolinha: com `steps`, de 15 em 15 graus; solto, só gruda perto do ângulo reto.
[[nodiscard]] double SnapReferenceTurn(double degrees, bool steps);

} // namespace Draw
