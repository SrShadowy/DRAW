#pragma once

#include "../core/canvas/canvas.hpp"
#include <istream>
#include <ostream>

namespace Draw {

// Apêndice das máscaras de camada desativadas no .draw (formato em draw_format.hpp), depois do de
// contorno. Sem máscara desativada não grava nada e o arquivo fica byte a byte o de antes;
// `even_if_empty` grava o apêndice vazio, para o que vem depois dele.
[[nodiscard]] bool HasInactiveMask(const Canvas& canvas) noexcept;
[[nodiscard]] Status WriteMaskOffChunk(std::ostream& file, const Canvas& canvas, bool even_if_empty = false);
[[nodiscard]] Status ReadMaskOffChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
