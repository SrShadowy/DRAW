#pragma once

namespace Draw {

class CanvasWidget;

// Falta de memória no meio de um traço (core/base/memory_reserve.hpp): o passo terminou com a
// reserva, e o próximo talvez não terminasse.
class CanvasMemoryGuard {
public:
    // Depois de cada passo do traço. Se a reserva foi usada e não volta, encerra o traço ali,
    // com o que já foi pintado. Quem libera a memória e avisa é a janela (StartMain::OnMemoryLow).
    static void AfterStrokeStep(CanvasWidget& widget);
};

} // namespace Draw
