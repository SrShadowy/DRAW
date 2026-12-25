#pragma once

#include "linework_model.hpp"
#include "../tiles/sparse_grid.hpp"
#include <utility>
#include <vector>

namespace Draw {

using TileCoord = std::pair<int32_t, int32_t>;

// Rasteriza a camada Linework no SparseGrid, ladrilho a ladrilho (256×256).
//
// Cada traço é a união de cápsulas de raio variável entre amostras consecutivas da curva; dentro
// de um traço a cobertura é o MÁXIMO (juntas não escurecem), e os traços são compostos em ordem
// com Source-Over em alfa não pré-multiplicado (mesma convenção do pincel, ADR-001).
//
// Os ladrilhos que interceptam `dirty` são limpos e repintados do zero com TODOS os traços que os
// tocam, então o resultado é idêntico a rasterizar o modelo inteiro. Ladrilho que fica vazio é
// removido (I4). Devolve os ladrilhos processados em ordem (ty, tx) crescente.
std::vector<TileCoord> RasterizeLinework(const LineworkModel& model, SparseGrid& grid, const RectI& dirty);

// Até onde vale pintar traço num documento: a folha e uma folha de folga para cada lado. A folga
// mantém a ponta que saiu da folha visível ao arrastar a camada de volta; sem limite, um traço com nós
// muito longe (arquivo ou sala) pediria bilhões de ladrilhos.
[[nodiscard]] RectI LineworkPaintLimits(int32_t canvas_w, int32_t canvas_h) noexcept;

// Limpa o grid e rasteriza o modelo inteiro.
std::vector<TileCoord> RasterizeAllLinework(const LineworkModel& model, SparseGrid& grid);

// Limpa o grid e rasteriza só a parte do modelo dentro do canvas. Ponto único de "grid derivado
// do modelo" usado por Load, Crop e Undo/Redo de Crop — evita tres copias da mesma logica.
std::vector<TileCoord> RasterizeLineworkInCanvas(const LineworkModel& model, SparseGrid& grid,
                                                 int32_t canvas_w, int32_t canvas_h);

} // namespace Draw
