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

class TransformOverlay {
public:
    static int GetCornerIndex(TransformHandle handle);
    static std::pair<int, int> GetEdgeIndices(TransformHandle handle);
    static QRectF GetHandleRect(TransformHandle handle, const QPointF corners[4]);
    static TransformHandle HitTest(Vec2 pos, const QPointF corners[4]);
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
