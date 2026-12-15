#pragma once

#include <QWidget>
#include <QImage>
#include <memory>
#include "../../core/canvas/canvas.hpp"

namespace Draw {

class NavigatorWidget : public QWidget {
    Q_OBJECT

public:
    explicit NavigatorWidget(QWidget* parent = nullptr);
    ~NavigatorWidget() override = default;

    void SetCanvas(std::shared_ptr<Canvas> canvas);
    void UpdateViewport(float zoom, float rotation, const QPointF& center, const QSizeF& view_size, bool flipped);
    void RefreshThumbnail();
    void UpdateThumbnail(const QImage& img);

signals:
    void zoomChanged(float zoom);
    void rotationChanged(float rotation_deg);
    void panChanged(float cx, float cy);
    void flipToggled();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QRectF GetThumbnailRect() const noexcept;
    void PanFromThumbnailPos(const QPointF& pos);

    std::shared_ptr<Canvas> canvas_;
    QImage thumbnail_cache_;
    float zoom_ = 1.0f;
    float rotation_ = 0.0f;
    QPointF canvas_center_{0.0, 0.0};
    QSizeF view_size_{800.0, 600.0};
    bool flipped_ = false;
    bool is_dragging_rect_ = false;
};

} // namespace Draw
