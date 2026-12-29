#pragma once

#include <QEvent>
#include <cstdint>

class QMouseEvent;

namespace Draw {

// F45 — entrada que não é caneta nem mouse de verdade. No Windows (Windows Ink) o dedo e a palma
// chegam como toque; recusado, o Qt o converte em clique de mouse e ele pinta. A caneta, além do
// evento de tablet, pode chegar repetida como mouse feito pelo sistema.
enum class PointerOrigin : uint8_t {
    Mouse,   // mouse ou touchpad de verdade
    Pen,     // caneta, aerógrafo ou puck de mesa digitalizadora
    Touch    // dedo ou palma na tela
};

[[nodiscard]] PointerOrigin OriginOf(const QMouseEvent& event) noexcept;

// Mouse que as superfícies de desenho descartam: vindo de toque na tela, ou clique/arrasto copiado
// da caneta quando a caneta já chega como tablet (`tablet_seen`). O movimento sem botão da caneta
// (pairando) sempre passa: é o que move a bolinha do pincel. Sem tablet visto, caneta-como-mouse
// continua valendo: há drivers que só entregam mouse.
[[nodiscard]] bool ShouldIgnoreMouse(const QMouseEvent& event, bool tablet_seen) noexcept;

[[nodiscard]] bool IsTouchEvent(QEvent::Type type) noexcept;

// F45a — com a variável de ambiente DRAW_INPUT_LOG=1, cada evento de ponteiro vai para o log
// (Ajuda → Registro do Programa): tipo, dispositivo, origem, botão e pressão. Movimentos só quando a
// origem muda, para o log não inundar. Sem a variável, não faz nada.
class InputDiagnostics {
public:
    [[nodiscard]] static bool Enabled() noexcept;
    static void Log(const QEvent* event);
};

} // namespace Draw
