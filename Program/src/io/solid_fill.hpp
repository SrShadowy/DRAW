#pragma once

#include "../core/canvas/canvas.hpp"
#include <cstddef>

namespace Draw {

// Folha inteira de uma cor só (máscara que esconde tudo em volta, cor padrão do Krita). O arquivo
// pede isso em poucos bytes: um ladrilho por posição daria gigabytes numa folha grande.

// Ladrilhos que um documento pode ter para ainda aceitar uma folha dessas (~27 folhas de 100000 px).
// Divididos quase não ocupam, mas cada posição ainda gasta uma entrada na grade.
inline constexpr size_t kMaxTilesForSolidFill = size_t{4} << 20;
// Maior folha que uma cor à vista pode cobrir (32768 x 32768 px). A imagem composta da janela não
// divide ladrilhos: aqui ela já ocupa 4 GB.
inline constexpr size_t kMaxVisibleSolidFillTiles = size_t{1} << 14;

enum class SolidFill { Visible, Mask };

[[nodiscard]] bool HasRoomForSolidFill(const Canvas& canvas, SolidFill kind);

// Pinta [0, width) x [0, height) de `color`, com as posições iguais DIVIDINDO o ladrilho (ver
// SparseGrid::ShareTiles). Troca o que havia na folha. Cor sem alfa não faz nada.
void FillSolidShared(SparseGrid& grid, int32_t width, int32_t height, Color32 color);

} // namespace Draw
