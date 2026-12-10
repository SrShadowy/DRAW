#pragma once

#include <istream>
#include <ostream>
#include "../core/canvas.hpp"

namespace Draw {

// Apêndice opcional de camadas Linework no .draw (F8d). Fica DEPOIS de todos os layer records:
// o leitor da v1 ignora estes bytes, então um arquivo novo abre em build antigo como raster
// achatado. Separado de draw_io.cpp para manter o arquivo dentro do teto de linhas.
[[nodiscard]] Status WriteLineworkChunk(std::ostream& file, const Canvas& canvas);
[[nodiscard]] Status ReadLineworkChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
