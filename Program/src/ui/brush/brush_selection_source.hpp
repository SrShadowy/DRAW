#pragma once

#include "../../brush/brush_tip.hpp"
#include <functional>
#include <memory>

namespace Draw {

class Canvas;

// F21d — copia a seleção do canvas (ou a camada ativa inteira, sem seleção) para uma máscara de
// ponta ou textura. Ponta: cobertura = alfa da camada dentro da seleção. Textura: cor da camada
// dentro da seleção, passada pelos ajustes do padrão. Nulo = sem camada ativa ou seleção vazia.
[[nodiscard]] std::shared_ptr<BrushTip> BrushMaskFromSelection(const Canvas& canvas, bool texture);

// Fonte usada pelo editor de pincel: `texture` = máscara de textura (true) ou de ponta (false).
using BrushSelectionSource = std::function<std::shared_ptr<BrushTip>(bool texture)>;

} // namespace Draw
