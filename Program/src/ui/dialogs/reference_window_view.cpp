#include "reference_window.h"
#include "ui_reference_window.h"

#include <QColor>
#include <QPushButton>
#include <QSignalBlocker>
#include <algorithm>

using Draw::NormalizeReferenceAngle;
using Draw::RotateReferencePoint;

void reference_window::SetZoom(double zoom)
{
    const double clamped = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (clamped != zoom_) {
        ZoomAt(ViewCenter(), clamped / zoom_);
    }
}

void reference_window::ZoomAt(const QPointF &view_pos, double factor)
{
    const double next = std::clamp(zoom_ * factor, kMinZoom, kMaxZoom);
    if (next == zoom_) {
        return;
    }
    const QPointF board_point = BoardPointAt(view_pos);
    zoom_ = next;
    pan_ = view_pos - ViewCenter() - RotateReferencePoint(rotation_deg_, board_point * zoom_);
    update();
}

void reference_window::SetRotationDegrees(double degrees)
{
    const double normalized = NormalizeReferenceAngle(degrees);
    const double delta = normalized - rotation_deg_;
    rotation_deg_ = normalized;
    pan_ = RotateReferencePoint(delta, pan_);
    update();
}

void reference_window::SetPan(const QPointF &pan)
{
    pan_ = pan;
    update();
}

void reference_window::FitToView()
{
    if (board_.Empty()) {
        zoom_ = 1.0;
        pan_ = QPointF();
        update();
        return;
    }
    const QRectF bounds = board_.Bounds();
    const QPointF corners[4] = {bounds.topLeft(), bounds.topRight(),
                                bounds.bottomRight(), bounds.bottomLeft()};
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
    bool first = true;
    for (const QPointF& corner : corners) {
        const QPointF point = RotateReferencePoint(rotation_deg_, corner);
        if (first) {
            min_x = max_x = point.x();
            min_y = max_y = point.y();
            first = false;
        } else {
            min_x = std::min(min_x, point.x());
            min_y = std::min(min_y, point.y());
            max_x = std::max(max_x, point.x());
            max_y = std::max(max_y, point.y());
        }
    }
    const double rotated_width = max_x - min_x;
    const double rotated_height = max_y - min_y;
    const QRectF area = ImageArea();
    if (rotated_width <= 0.0 || rotated_height <= 0.0) {
        return;
    }
    zoom_ = std::clamp(std::min(area.width() / rotated_width,
                                area.height() / rotated_height) * kFitMargin,
                       kMinZoom, kMaxZoom);
    const QPointF rotated_center((min_x + max_x) * 0.5, (min_y + max_y) * 0.5);
    pan_ = -rotated_center * zoom_;
    update();
}

void reference_window::ResetViewToActualSize()
{
    zoom_ = 1.0;
    pan_ = board_.Empty() ? QPointF()
                          : -RotateReferencePoint(rotation_deg_, board_.Bounds().center());
    update();
}

QPointF reference_window::ViewCenter() const noexcept
{
    return QPointF(static_cast<double>(ui->imageView->width()) * 0.5,
                   static_cast<double>(ui->imageView->height()) * 0.5);
}

QPointF reference_window::PlacementForNewImage() const
{
    QPointF point = BoardPointAt(ViewCenter());
    while (board_.HitTest(point) >= 0) {
        point += QPointF(kImageGap, kImageGap);
    }
    return point;
}

QPointF reference_window::BoardPointAt(const QPointF &view_pos) const
{
    const QPointF delta = view_pos - ViewCenter() - pan_;
    return RotateReferencePoint(-rotation_deg_, delta) / zoom_;
}

QPointF reference_window::ViewPointOf(const QPointF &board_point) const
{
    return ViewCenter() + pan_ +
           RotateReferencePoint(rotation_deg_, board_point * zoom_);
}

QRect reference_window::ImageArea() const noexcept
{
    return ui->imageView->rect();
}

void reference_window::SetPickMode(bool on) noexcept
{
    pick_mode_ = on;
    if (ui->btnPick->isChecked() != on) {
        const QSignalBlocker block(ui->btnPick);
        ui->btnPick->setChecked(on);
    }
    UpdateHoverCursor();
}

void reference_window::PickColorAt(const QPointF &view_pos)
{
    if (board_.Empty()) {
        return;
    }
    const QColor color = board_.ColorAt(BoardPointAt(view_pos));
    if (!color.isValid()) {
        return;
    }
    emit colorPicked(Draw::Color32(static_cast<uint8_t>(color.red()),
                                   static_cast<uint8_t>(color.green()),
                                   static_cast<uint8_t>(color.blue()),
                                   static_cast<uint8_t>(color.alpha())));
}
