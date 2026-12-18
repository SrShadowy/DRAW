#pragma once

namespace Draw {

class BrushEngine;
class CanvasWidget;

// Maior tempo que um traço em andamento fica pintado sem aparecer na tela (~30 quadros por segundo).
inline constexpr double kStrokePresentIntervalMs = 33.0;

// Traço pesado na tela. Enquanto este objeto existe, cada carimbo que `engine` termina confere há
// quanto tempo a tela não mostra o que o traço já pintou; passou de kStrokePresentIntervalMs, a
// área pintada é repintada ali mesmo, no meio do passo. A contagem atravessa eventos: vale tanto
// para um carimbo demorado (pincel gigante) quanto para muitos eventos da caneta acumulados.
// Só repinta: nenhum evento é atendido, então os pontos chegam ao motor na ordem de sempre e o fim
// do traço, o desfazer e a sala não mudam. Envolve cada chamada ao motor feita pelo canvas.
class StrokePresentScope {
public:
    StrokePresentScope(CanvasWidget& widget, BrushEngine& engine);
    ~StrokePresentScope();
    StrokePresentScope(const StrokePresentScope&) = delete;
    StrokePresentScope& operator=(const StrokePresentScope&) = delete;

private:
    CanvasWidget& widget_;
    BrushEngine& engine_;
    bool opened_wait_ = false;   // foi este passo que abriu a espera do que a tela não mostrou
    bool stamped_ = false;       // o passo pintou algum carimbo
};

} // namespace Draw
