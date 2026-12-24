#pragma once

#include "../../core/base/types.hpp"
#include "../color/eyedropper_loupe.hpp"
#include <QPointF>
#include <QPointer>

namespace Draw {

class CanvasWidget;

struct CanvasEyedropperState {
    CanvasEyedropperState() = default;
    CanvasEyedropperState(const CanvasEyedropperState&) = delete;
    CanvasEyedropperState& operator=(const CanvasEyedropperState&) = delete;
    ~CanvasEyedropperState() { delete loupe; }

    Color32 picked{};            // última cor por onde passou (vira o colorPicked ao soltar)
    Color32 before{};            // a cor em uso quando o gesto começou
    QPointF at;                  // a ponta, em pixels do canvas na tela
    bool pointer_inside = false;
    bool loupe_enabled = true;
    QPointer<EyedropperLoupe> loupe;   // filha da janela: pode morrer antes do canvas
};

// Conta-gotas no canvas: a ferramenta e a tecla temporária fazem o mesmo gesto. Arrastar mostra a cor
// ao vivo (colorPreviewed); só ao soltar ela é escolhida (colorPicked).
class CanvasEyedropperHandler {
public:
    static void Begin(CanvasWidget& w, Vec2 canvas_pos);
    static void Drag(CanvasWidget& w, Vec2 canvas_pos);
    static void End(CanvasWidget& w);

    static void PointerAt(CanvasWidget& w, const QPointF& screen_pos) noexcept;
    static void PointerLeft(CanvasWidget& w);
    // Mostra, move ou esconde a lupa conforme a ferramenta, as teclas seguradas e a ponta.
    static void RefreshLoupe(CanvasWidget& w);
    static void SetLoupeEnabled(CanvasWidget& w, bool enabled);

private:
    static bool WouldPick(const CanvasWidget& w);
};

} // namespace Draw
