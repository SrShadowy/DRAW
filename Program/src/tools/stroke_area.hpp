#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/selection/selection.hpp"

namespace Draw {

// F65 — quanto a área entra por baixo da linha de referência, em pixels: a borda suave da linha
// deixaria uma franja sem apagar encostada nela. Nunca passa para o outro lado.
inline constexpr int32_t kStrokeAreaUnderLinePx = 2;

// F65 — há linha para segurar o traço: alguma camada de referência visível.
[[nodiscard]] bool HasStrokeAreaLines(const Canvas& canvas) noexcept;

// F65 — a área fechada pelas linhas das camadas de referência em que o traço começou, já cruzada com a
// seleção do usuário. O carimbo a usa no lugar da seleção: nada fora dela muda.
//
// Começando em cima de uma linha, vale o ponto vazio mais próximo a até `reach_px` (o raio do pincel).
// Abertura na linha de até `gap_px` conta como fechada (0 = nenhuma): a área para no meio dela, como no balde.
// Se a própria camada riscada é de referência, a área para antes da linha, que assim não é apagada.
//
// false = sem camada de referência visível (HasStrokeAreaLines): não há área, o traço segue como sempre (`out` intacta).
[[nodiscard]] bool BuildStrokeArea(const Canvas& canvas, const Layer& target, Vec2 start, double reach_px,
                                   int32_t gap_px, Selection& out);

} // namespace Draw
