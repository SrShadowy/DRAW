#pragma once

#include "transform_tool.hpp"
#include <QPointF>
#include <QRectF>

namespace Draw {

// Aplica rotação incremental (em graus) ao redor do centroide dos 4 cantos.
void ApplyTransformRotation(QPointF corners[4], double deg);

// Espelha os vértices horizontal ou verticalmente sem perder correspondência de cantos.
void FlipTransformHorizontal(QPointF corners[4]);
void FlipTransformVertical(QPointF corners[4]);

// Calcula o retângulo inicial ajustado à viewport ao colar uma camada grande.
QRectF ComputePastedInitialRect(int canvas_w, int canvas_h, const RectI& src_rect, int sw, int sh);

// Executa a atualização geométrica para um passo de arraste da alça selecionada.
bool ApplyTransformDrag(TransformMode mode,
                        TransformHandle handle,
                        const Vec2& drag_start_pos,
                        const QRectF& drag_start_rect,
                        const QPointF drag_start_corners[4],
                        Vec2 canvas_pos,
                        bool keep_aspect,
                        bool ctrl_held,
                        QRectF& dst_rect,
                        QPointF corners[4],
                        bool& is_distorted);

} // namespace Draw
