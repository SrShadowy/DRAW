#pragma once

#include "../../brush/brush_preset.hpp"

class QWidget;

namespace Draw {

// Exportar um pincel (.drawbrush) ou os pincéis personalizados num pacote (.drawbrushes): diálogo de
// arquivo, gravação e aviso de falha. Nada aqui muda o BrushManager.
void ExportBrushFileInteractive(QWidget* parent, const BrushPreset& preset);
void ExportCustomBrushPackInteractive(QWidget* parent);

} // namespace Draw
