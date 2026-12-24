#pragma once

#include "../../brush/brush_preset.hpp"
#include "../../core/effects/gradient_ramp.hpp"
#include <vector>

class QWidget;

namespace Draw {

// Exportar um pincel (.drawbrush) ou os pincéis personalizados num pacote (.drawbrushes), junto com
// os degradês da pessoa (F55): diálogo de
// arquivo, gravação e aviso de falha. Nada aqui muda o BrushManager.
void ExportBrushFileInteractive(QWidget* parent, const BrushPreset& preset);
void ExportCustomBrushPackInteractive(QWidget* parent, const std::vector<GradientPreset>& gradients);

} // namespace Draw
