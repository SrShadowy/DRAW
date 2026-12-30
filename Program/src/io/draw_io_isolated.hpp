#pragma once

#include "../core/canvas/canvas.hpp"
#include <istream>
#include <ostream>

namespace Draw {

// Apêndice das pastas isoladas no .draw (formato em draw_format.hpp), depois do das máscaras
// desativadas. Sem pasta isolada não grava nada e o arquivo fica byte a byte o de antes.
[[nodiscard]] bool HasIsolatedFolder(const Canvas& canvas) noexcept;
// `even_if_empty`: grava o cabeçalho sem pastas, para quem vem depois dele.
[[nodiscard]] Status WriteIsolatedChunk(std::ostream& file, const Canvas& canvas, bool even_if_empty = false);
[[nodiscard]] Status ReadIsolatedChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
