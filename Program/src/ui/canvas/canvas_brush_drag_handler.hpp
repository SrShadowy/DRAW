#pragma once

#include "../../core/base/types.hpp"
#include <QPoint>

class QPainter;

namespace Draw {

class CanvasWidget;
struct CanvasPointerEvent;

// F36c — Ctrl+Alt + arrastar com uma ferramenta de pincel: a vertical muda o tamanho e a
// horizontal a densidade, sem pintar. O anel fica preso onde o arraste começou e mostra o tamanho
// ao vivo; soltar confirma. Qual lado aumenta cada eixo vem de `InputSettings::brush_drag`.

// Folga por eixo, em px de tela: a mão tremendo num eixo não mexe no outro.
inline constexpr int kBrushDragDeadZonePx = 4;
// Px de tela (fora da folga) por passo de `]`: o mesmo ritmo multiplicativo das teclas.
inline constexpr double kBrushDragPxPerSizeStep = 20.0;
// Densidade por px de tela (fora da folga): 200 px percorrem a faixa inteira.
inline constexpr double kBrushDragDensityPerPx = 0.005;

// Valores do pincel quando o arraste começou (o ponto inicial é o `nav_start_pos_` do canvas).
struct BrushDragState {
    double start_size{};
    double start_density{};
};

class CanvasBrushDragHandler {
public:
    // true = o arraste começou (Ctrl+Alt com ferramenta de pincel, fora da transformação).
    static bool HandlePress(CanvasWidget& w, const CanvasPointerEvent& ev);
    // Aplica tamanho e densidade para o ponteiro em `screen_pt` (só durante o arraste).
    static void Drag(CanvasWidget& w, QPoint screen_pt);
    // Centro do anel do pincel, em px de canvas: o ponto inicial durante o arraste, o cursor fora dele.
    [[nodiscard]] static Vec2 RingCenter(const CanvasWidget& w);
    // Tamanho e densidade ao lado do anel, em coordenadas de tela (só durante o arraste).
    static void DrawReadout(QPainter& painter, const CanvasWidget& w);
};

} // namespace Draw
