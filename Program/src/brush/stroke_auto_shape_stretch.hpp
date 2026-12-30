#pragma once

#include "stroke_auto_shape.hpp"

namespace Draw {

// F26b — ajustar a forma reconhecida com a caneta ainda encostada.
struct AutoShapeStretch {
    Vec2 grab;            // onde a caneta estava quando a forma apareceu (canvas)
    Vec2 to;              // onde ela está agora
    Vec2 screen_right;    // a direita e o alto da TELA em direções do canvas (unitárias): a folha pode
    Vec2 screen_up;       // estar girada ou espelhada
    bool keep_proportion = false;   // na reta: ângulo de 15 em 15 graus
};

// A forma esticada. A reta gira e cresce com o começo parado; as outras crescem a partir do centro, a
// largura e a altura cada uma pelo que a caneta andou no eixo dela. O lado em que a caneta estava é o que
// a acompanha. Retângulo e elipse esticam nos próprios eixos, sem entortar.
[[nodiscard]] AutoShape StretchAutoShape(const AutoShape& shape, const AutoShapeStretch& stretch);

} // namespace Draw
