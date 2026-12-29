#pragma once

class QFrame;
class QRadioButton;

namespace Draw {

// Um quadro de opção: clicar em qualquer parte dele marca o `radio`, e o quadro marcado muda de cor.
void MakeOptionFrame(QFrame& frame, QRadioButton& radio);

} // namespace Draw
