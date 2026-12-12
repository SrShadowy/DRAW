#pragma once

#include "../core/types.hpp"
#include "../core/canvas.hpp"
#include <QPainter>
#include <QImage>
#include <QRectF>
#include <QCursor>
#include <algorithm>
#include <unordered_map>

namespace Draw {

enum class TransformMode {
    ScaleRotate = 0,
    Skew,
    Distort
};

enum class TransformHandle {
    None = 0,
    Move,
    TopLeft,
    Top,
    TopRight,
    Right,
    BottomRight,
    Bottom,
    BottomLeft,
    Left,
    Rotate
};

class TransformTool {
public:
    TransformTool() = default;
    ~TransformTool() = default;

    [[nodiscard]] bool IsActive() const noexcept {
        return is_active_;
    }
    [[nodiscard]] QRectF GetBoundingBox() const {
        double min_x = corners_[0].x();
        double max_x = corners_[0].x();
        double min_y = corners_[0].y();
        double max_y = corners_[0].y();
        for (int i = 1; i < 4; ++i) {
            min_x = std::min(min_x, corners_[i].x());
            max_x = std::max(max_x, corners_[i].x());
            min_y = std::min(min_y, corners_[i].y());
            max_y = std::max(max_y, corners_[i].y());
        }
        return QRectF(min_x, min_y, max_x - min_x, max_y - min_y);
    }
    void SetMode(TransformMode mode) noexcept {
        mode_ = mode;
    }
    [[nodiscard]] TransformMode Mode() const noexcept {
        return mode_;
    }

    [[nodiscard]] const std::unordered_map<uint64_t, TilePtr>& OldTiles() const noexcept {
        return orig_tiles_;
    }

    [[nodiscard]] bool IsPastedLayer() const noexcept {
        return is_pasted_layer_;
    }
    [[nodiscard]] int PastedLayerId() const noexcept {
        return pasted_layer_id_;
    }
    void ResetPastedState() noexcept {
        is_pasted_layer_ = false;
        pasted_layer_id_ = 0;
    }

    void Begin(Canvas& canvas);
    void BeginPastedLayer(Canvas& canvas, int layer_id);
    RectI Confirm(Canvas& canvas);
    RectI Cancel(Canvas& canvas);

    void RotateDegrees(double deg);
    // Setas: desloca o quadro inteiro em px de canvas. Ignorado durante um arraste de alça.
    bool Nudge(double dx, double dy);
    void FlipH();
    void FlipV();

    bool MousePress(Vec2 canvas_pos);
    bool MouseMove(Vec2 canvas_pos, bool keep_aspect, bool ctrl_held = false);
    void MouseRelease();

    void DrawOverlay(QPainter& painter, const Canvas& canvas);
    [[nodiscard]] Qt::CursorShape GetCursor(Vec2 canvas_pos) const;

private:
    TransformHandle HitTest(Vec2 canvas_pos) const;
    QRectF GetHandleRect(TransformHandle handle) const;

    bool is_active_ = false;
    bool is_pasted_layer_ = false;
    int pasted_layer_id_ = 0;
    TransformMode mode_ = TransformMode::ScaleRotate;
    TransformHandle current_handle_ = TransformHandle::None;

    RectI src_rect_;
    QRectF dst_rect_;
    QPointF corners_[4];
    bool is_distorted_ = false;

    QImage captured_image_;
    std::unordered_map<uint64_t, TilePtr> orig_tiles_;
    Vec2 drag_start_pos_{0, 0};
    QRectF drag_start_rect_;
    QPointF drag_start_corners_[4];
};

} // namespace Draw
