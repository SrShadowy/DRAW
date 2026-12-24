#pragma once

#include <istream>
#include <ostream>
#include "draw_io_tiles.hpp"
#include "../core/canvas/canvas.hpp"

namespace Draw {

// Apêndice de tinta molhada do .draw (F21h, ADR 002; formato em draw_format.hpp). Gravar só faz
// algo se alguma camada tem tinta ainda molhada; nesse caso, sem camada Linework, grava antes um
// apêndice Linework vazio (o leitor antigo só tolera bytes depois de um). Ler: chamar depois de
// ReadLineworkChunk; cauda ausente, de outra versão ou estranha é ignorada (o documento abre seco).
// Há umidade gravável (algum ladrilho com célula ainda molhada)? Usado por apêndices posteriores
// para saber se precisam gravar um apêndice vazio antes do seu.
[[nodiscard]] bool HasWetContent(const Canvas& canvas) noexcept;
[[nodiscard]] Status WriteWetChunk(std::ostream& file, const Canvas& canvas);
// Apêndice vazio para um efeito novo escrito depois dele (ex.: contorno de grupo).
[[nodiscard]] Status WriteEmptyWetChunk(std::ostream& file, const Canvas& canvas);
[[nodiscard]] Status ReadWetChunk(std::istream& file, Canvas& out_canvas, TileReadBudget& budget);

} // namespace Draw
