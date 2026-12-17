#pragma once

#include <QPainter>
#include <QImage>
#include <QRectF>
#include <QPointF>
#include <QCursor>
#include <functional>
#include <utility>
#include "../core/base/types.hpp"

namespace Draw {

enum class TransformHandle;
enum class TransformMode;

// Medidas do quadro do Ctrl+T em px de TELA: alças, haste do giro e folgas de clique têm o mesmo
// tamanho em qualquer zoom (num canvas grande visto de longe, em px de canvas sumiam).
inline constexpr double kTransformFramePenPx = 1.5;
inline constexpr double kTransformHandleSizePx = 8;
inline constexpr double kTransformRotateStemPx = 26;
inline constexpr double kTransformRotateHitMarginPx = 8;
inline constexpr double kTransformCornerHitRadiusPx = 14;
inline constexpr double kTransformRotateRingRadiusPx = 32;   // em volta do canto, por fora da alça
inline constexpr double kTransformEdgeHitMarginPx = 6;
// Abaixo disto o zoom não é usado na conta (vista ainda sem tamanho).
inline constexpr double kTransformMinViewZoom = 0.001;

class TransformOverlay {
public:
    static int GetCornerIndex(TransformHandle handle);
    static std::pair<int, int> GetEdgeIndices(TransformHandle handle);
    // `view_zoom` = px de tela por px de canvas. As alças são devolvidas em px de canvas, do
    // tamanho que dá as medidas acima na tela.
    static QRectF GetHandleRect(TransformHandle handle, const QPointF corners[4], double view_zoom = 1);
    static TransformHandle HitTest(Vec2 pos, const QPointF corners[4], double view_zoom = 1);
    static Qt::CursorShape GetCursor(TransformHandle handle, TransformMode mode);

    static void Draw(QPainter& painter,
                     bool is_active,
                     const QImage& captured_image,
                     const QPointF corners[4],
                     const QRectF& dst_rect,
                     bool is_distorted,
                     const std::function<QRectF(TransformHandle)>& get_handle_rect_fn);
};

} // namespace Draw
