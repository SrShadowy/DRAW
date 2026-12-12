#pragma once

class QWidget;

namespace Draw {

// F45c — desliga, na janela de topo de `widget`, o que o Windows Ink faz por conta própria com a
// caneta e o dedo: o círculo de retorno do toque, "pressionar e segurar" virando botão direito, o
// retorno do botão lateral e os flicks. A pressão, a inclinação e o traço não passam por aqui.
// Idempotente (pode ser chamada a cada exibição); fora do Windows não faz nada. Com a variável de
// ambiente DRAW_INK_FEEDBACK=1 também não faz nada (diagnóstico numa mesa de verdade).
void DisableWindowsInkFeedback(QWidget* widget);

} // namespace Draw
