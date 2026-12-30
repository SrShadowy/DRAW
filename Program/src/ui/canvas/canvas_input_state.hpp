#pragma once

#include "../../core/base/types.hpp"

#include <QElapsedTimer>
#include <QPoint>
#include <cstdint>

namespace Draw {

// O que o canvas lembra entre um evento de mouse, caneta ou teclado e o seguinte.

// Teclas seguradas. F48: qualquer uma pode ser a tecla de qualquer função da tabela.
struct HeldKeys {
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    bool space = false;
};

// F19 — airbrush com o mouse parado: último ponto cru do traço e há quanto tempo chegou.
struct StrokeInputSample {
    Vec2 screen_pos;
    double pressure = 1;
    double tilt{};
    double azimuth{};
    double timestamp{};
};

struct StrokeInputState {
    StrokeInputSample last;
    QElapsedTimer since_last;
};

// Clique com o direito: o menu abre no soltar, e um arrasto cancela. O evento de contexto da
// plataforma é engolido em `contextMenuEvent` para não abrir dois menus. Começa cancelado:
// só uma pressão (fora de traço) abre a porta para o menu.
struct ContextClickState {
    QPoint pos;
    bool cancelled = true;
    bool dragged = false;
    // A caneta mandou eventos com o botão apertado: há driver que entrega o botão lateral como clique de um
    // mouse virtual, e aí o ponteiro anda com a mão sem ser arrasto.
    bool pen_moving = false;

    [[nodiscard]] bool IsClick() const noexcept { return !cancelled && (!dragged || pen_moving); }
};

// F48: o que o gesto começado num botão lateral da caneta está fazendo.
enum class PenButtonGesture : uint8_t { None, Swallow, Menu, Navigation, Eraser };

} // namespace Draw
