#pragma once

#include <istream>
#include <ostream>
#include "../core/canvas/canvas.hpp"

namespace Draw {

// Apêndice do efeito de contorno de grupo no .draw (formato em draw_format.hpp). Chamado depois de
// ReadWetChunk/WriteWetChunk. Sem efeito, não grava nada e o arquivo fica byte a byte o de antes;
// com efeito, grava apêndices vazios de Linework/umidade se o documento não tiver nenhum deles,
// para que um leitor antigo continue achando só chunks que conhece.
// `even_if_empty`: grava o cabeçalho sem camadas, para quem vem depois dele.
[[nodiscard]] Status WriteBorderChunk(std::ostream& file, const Canvas& canvas, bool even_if_empty = false);
[[nodiscard]] Status ReadBorderChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
