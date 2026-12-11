#pragma once

#include <istream>
#include <ostream>
#include "../core/canvas.hpp"

namespace Draw {

// Apêndice de tinta molhada do .draw (F21h, ADR 002; formato em draw_format.hpp). Gravar só faz
// algo se alguma camada tem tinta ainda molhada; nesse caso, sem camada Linework, grava antes um
// apêndice Linework vazio (o leitor antigo só tolera bytes depois de um). Ler: chamar depois de
// ReadLineworkChunk; cauda ausente, de outra versão ou estranha é ignorada (o documento abre seco).
[[nodiscard]] Status WriteWetChunk(std::ostream& file, const Canvas& canvas);
[[nodiscard]] Status ReadWetChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
