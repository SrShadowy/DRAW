#pragma once

#include "../../core/canvas/canvas.hpp"
#include <QString>

class QWidget;

namespace Draw {

// Antes de gravar em .sai2, .psd ou .psb: mostra o que o formato não guarda deste documento e pergunta
// se salva mesmo assim (canvas grande demais para o PSD só avisa e recusa). Outros formatos: true.
[[nodiscard]] bool ConfirmFormatCompatibility(QWidget* parent, const QString& path, const Canvas& canvas);

} // namespace Draw
