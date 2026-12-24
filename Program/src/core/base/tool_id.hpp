#pragma once

#include <cstdint>

namespace Draw {

// Lista de ferramentas disponíveis na grade principal.
enum class ToolId : uint8_t {
    Pen = 0,
    Airbrush,
    Brush,
    Water,
    Marker,
    Eraser,
    Blur,
    Smudge,
    BinaryPen,
    Bucket,
    Gradient,
    Crop,
    Eyedropper,
    SelectRect,
    SelectLasso,
    SelectWand,
    Move,
    Hand,
    Zoom,
    Rotate,
    // Ferramentas da camada Linework (SAI 2 §16). Sempre no FIM: o valor numérico é persistido
    // (BrushStateStore "tool:N" e layout active_tool_id).
    LineworkPen,
    LineworkEraser,
    LineworkWeight,
    LineworkColor,
    LineworkEdit,
    LineworkPressure,
    LineworkCurve,
    LineworkLine,
    // F41c/F41d: régua e guias de perspectiva. Não pinta: define a guia que prende o traço.
    Ruler,
    // Caneta e borracha de seleção: o traço soma ou tira área da seleção (borda dura). Também no
    // fim, pelo mesmo motivo das de Linework.
    SelectPen,
    SelectEraser,
    // F22: liquify. Deforma os pixels com um pincel (campo de deslocamento); também no fim.
    Liquify,
    // F54: formas (linha, retângulo, elipse) com o último pincel usado; também no fim.
    Shape
};

} // namespace Draw
