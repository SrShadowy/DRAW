#pragma once

#include "../core/canvas/canvas.hpp"
#include <istream>
#include <ostream>

namespace Draw {

// Apêndice das direções fixas dos nós de Linework (formato em draw_format.hpp), depois do das pastas
// isoladas. Sem nenhuma, não grava nada e o arquivo fica byte a byte o de antes.
[[nodiscard]] bool HasFixedTangents(const Canvas& canvas) noexcept;
[[nodiscard]] Status WriteLineworkTangentChunk(std::ostream& file, const Canvas& canvas);
// Só depois de ReadLineworkChunk: acerta os traços já lidos e refaz os pixels deles.
[[nodiscard]] Status ReadLineworkTangentChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
