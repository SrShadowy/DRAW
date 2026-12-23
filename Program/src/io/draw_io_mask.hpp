#pragma once

#include "../core/canvas/canvas.hpp"
#include <istream>
#include <ostream>

namespace Draw {

// Apêndice das máscaras de camada desativadas no .draw (formato em draw_format.hpp), depois do de
// contorno. Sem máscara desativada não grava nada e o arquivo fica byte a byte o de antes.
[[nodiscard]] bool HasInactiveMask(const Canvas& canvas) noexcept;
[[nodiscard]] Status WriteMaskOffChunk(std::ostream& file, const Canvas& canvas);
[[nodiscard]] Status ReadMaskOffChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
