#pragma once

#include "../../brush/brush_params.hpp"
#include <QKeyEvent>

namespace Draw {

class CanvasWidget;

// Despachante modular de eventos de teclado do Canvas
class CanvasKeyHandler {
public:
    static bool HandleKeyPress(CanvasWidget& w, QKeyEvent* event);
    static bool HandleKeyRelease(CanvasWidget& w, QKeyEvent* event);

    // Comandos dos atalhos editáveis (KeymapManager). Nudge devolve false quando nada se move
    // (ferramenta sem ajuste fino): a tecla segue para o resto da janela.
    static bool Nudge(CanvasWidget& w, int dx, int dy);
    static void StepBrushSize(CanvasWidget& w, bool grow);
    static void StepBrushDensity(CanvasWidget& w, bool raise);
    static void SetBrushDensity(CanvasWidget& w, double density);
    static void StepBrushHardness(CanvasWidget& w, bool raise);
    // F36c (Ctrl+Alt + arrastar): tamanho a `steps` passos de `]` de `size` (negativo = `[`) e
    // densidade somada de `delta`, no ritmo e nos limites das teclas. Passo ou delta zero devolve o
    // valor intacto (o eixo parado não muda). SetBrushSizeAndDensity aplica os dois de uma vez.
    [[nodiscard]] static double BrushSizeAfterSteps(double size, double steps) noexcept;
    [[nodiscard]] static double BrushDensityAfterDelta(double density, double delta) noexcept;
    static void SetBrushSizeAndDensity(CanvasWidget& w, double size, double density);

private:
    static bool HandleCtrlKeyShortcut(CanvasWidget& w, Qt::KeyboardModifiers mods, int key);
    static bool NudgeSelection(CanvasWidget& w, int dx, int dy);
    static void ApplyBrushParams(CanvasWidget& w, const BrushParams& params);
    static bool HandleConfirmOrCancelKey(CanvasWidget& w, int key);
};

} // namespace Draw
