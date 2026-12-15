#pragma once

#include "../../io/draw_io.hpp"
#include <QString>

class QWidget;

namespace Draw {

// Depois de abrir um arquivo: avisa dos ladrilhos danificados (.draw) e, num aviso só, do que o
// arquivo tinha e o DRAW não abre (.kra, F46c). Sem nada a dizer, não mostra nada.
void WarnAboutOpenedFile(QWidget& window, const QString& path, const DrawLoadReport& report);

} // namespace Draw
