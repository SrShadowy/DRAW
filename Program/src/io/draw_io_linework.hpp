#pragma once

#include <istream>
#include <ostream>
#include "../core/canvas/canvas.hpp"

namespace Draw {

// Apêndice opcional de camadas Linework no .draw (F8d). Fica DEPOIS de todos os layer records:
// o leitor da v1 ignora estes bytes, então um arquivo novo abre em build antigo como raster
// achatado. Separado de draw_io.cpp para manter o arquivo dentro do teto de linhas.
[[nodiscard]] Status WriteLineworkChunk(std::ostream& file, const Canvas& canvas);
// Apêndice vazio: escrito por um efeito novo (ex.: contorno de grupo) quando o documento não tem
// Linework e precisa deixar um apêndice conhecido antes do seu próprio.
[[nodiscard]] Status WriteEmptyLineworkChunk(std::ostream& file);
[[nodiscard]] Status ReadLineworkChunk(std::istream& file, Canvas& out_canvas);

} // namespace Draw
