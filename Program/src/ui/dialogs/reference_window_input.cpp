#include "reference_window.h"
#include "reference_window_io.hpp"
#include "ui_reference_window.h"
#include "../common/ui_text.hpp"

#include <QCloseEvent>
#include <QColor>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDialog>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

using Draw::ReferenceBoard;

void reference_window::PaintBoard(QPainter &painter, const QRect &area)
{
    painter.fillRect(area, QColor(38, 38, 38));
    if (board_.Empty()) {
        painter.setPen(QColor(180, 180, 180));
        painter.drawText(area, Qt::AlignCenter | Qt::TextWordWrap,
                         Draw::UiText::tr("Arraste imagens (PNG/JPG/KRA) para cá ou use Abrir/Colar.\n"
                                        "Roda: zoom no cursor · Ctrl+roda: tamanho · "
                                        "Ctrl+Shift+roda: girar · Conta-gotas (ou Alt): pegar cor"));
        return;
    }

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.save();
    painter.translate(ViewCenter());
    painter.translate(pan_);
    painter.rotate(rotation_deg_);
    painter.scale(zoom_, zoom_);
    for (size_t i = 0; i < board_.Count(); ++i) {
        const ReferenceBoard::Item& item = board_.At(i);
        if (item.image.isNull()) {
            continue;
        }
        painter.save();
        painter.translate(item.center);
        painter.rotate(item.rotation_deg);
        painter.scale(item.scale, item.scale);
        const double width = static_cast<double>(item.image.width());
        const double height = static_cast<double>(item.image.height());
        const QRectF rect(-width / 2, -height / 2, width, height);
        painter.drawImage(rect.topLeft(), item.image);
        if (!pick_mode_ && static_cast<int>(i) == selected_) {
            QPen pen(QColor(90, 170, 255));
            pen.setCosmetic(true);
            pen.setWidthF(kSelectionPenWidth);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(rect);
        }
        painter.restore();
    }
    painter.restore();
}

void reference_window::HandleWheel(QWheelEvent *wheel)
{
    const int delta = wheel->angleDelta().y();
    if (delta == 0) {
        return;
    }
    const QPointF pos = wheel->position();
    const double step = delta > 0 ? kZoomStep : 1 / kZoomStep;
    if (wheel->modifiers() & Qt::ControlModifier) {
        const int hit = board_.HitTest(BoardPointAt(pos));
        if (hit >= 0) {
            SelectImage(hit);
            const auto index = static_cast<size_t>(selected_);
            if (wheel->modifiers() & Qt::ShiftModifier) {
                const double direction = delta > 0 ? 1 : -1;
                board_.Rotate(index, board_.At(index).rotation_deg +
                                         direction * ReferenceBoard::kItemRotationStepDeg);
            } else {
                board_.Scale(index, board_.At(index).scale * step, BoardPointAt(pos));
            }
            BoardChanged();
            return;
        }
    }
    ZoomAt(pos, step);
}

void reference_window::HandleMousePress(QMouseEvent *mouse)
{
    const QPointF pos = mouse->position();
    if (mouse->button() == Qt::MiddleButton) {
        HideLoupe();   // volta no próximo movimento depois de soltar
        panning_ = true;
        last_screen_pos_ = pos;
        ui->imageView->setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (mouse->button() != Qt::LeftButton) {
        return;
    }
    if (pick_mode_ || PickKeyHeld(mouse->modifiers())) {
        picking_ = true;
        picking_color_.reset();
        if (current_color_) {
            color_before_pick_ = current_color_();
        }
        PreviewColorAt(pos);
        return;
    }
    const int hit = board_.HitTest(BoardPointAt(pos));
    if (hit >= 0) {
        SelectImage(hit);
        dragging_item_ = true;
        last_board_pos_ = BoardPointAt(pos);
        ui->imageView->setCursor(Qt::SizeAllCursor);
    } else {
        SelectImage(-1);
        panning_ = true;
        last_screen_pos_ = pos;
        ui->imageView->setCursor(Qt::ClosedHandCursor);
    }
}

void reference_window::HandleMouseMove(QMouseEvent *mouse)
{
    if (picking_) {
        PreviewColorAt(mouse->position());
        return;
    }
    if (dragging_item_ && selected_ >= 0) {
        const QPointF now = BoardPointAt(mouse->position());
        board_.Move(static_cast<size_t>(selected_), now - last_board_pos_);
        last_board_pos_ = now;
        BoardChanged();
        return;
    }
    if (panning_) {
        pan_ += mouse->position() - last_screen_pos_;
        last_screen_pos_ = mouse->position();
        BoardChanged();
        return;
    }
    if (pick_mode_ || PickKeyHeld(mouse->modifiers())) {
        ShowLoupeAt(mouse->position());
    } else {
        HideLoupe();
    }
    UpdateHoverCursor();
}

void reference_window::HandleMouseRelease(QMouseEvent *mouse)
{
    if (mouse->button() == Qt::LeftButton) {
        if (picking_ && picking_color_) {
            emit colorPicked(*picking_color_);   // só a cor final entra nas recentes
        }
        picking_ = false;
        color_before_pick_.reset();
        dragging_item_ = false;
        panning_ = false;
    } else if (mouse->button() == Qt::MiddleButton) {
        panning_ = false;
    }
    UpdateHoverCursor();
}

void reference_window::UpdateHoverCursor()
{
    if (pick_mode_ || PickKeyHeld(QGuiApplication::queryKeyboardModifiers())) {
        ui->imageView->setCursor(Qt::CrossCursor);
        return;
    }
    const QPoint pos = ui->imageView->mapFromGlobal(QCursor::pos());
    const bool over_image = ui->imageView->rect().contains(pos) &&
                            board_.HitTest(BoardPointAt(pos)) >= 0;
    ui->imageView->setCursor(over_image ? Qt::SizeAllCursor : Qt::OpenHandCursor);
}

void reference_window::RotateSelectedOrBoard(double degrees)
{
    if (selected_ >= 0) {
        const auto index = static_cast<size_t>(selected_);
        board_.Rotate(index, board_.At(index).rotation_deg + degrees);
        BoardChanged();
        return;
    }
    SetRotationDegrees(rotation_deg_ + degrees);
}

bool reference_window::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != ui->imageView) {
        return QWidget::eventFilter(watched, event);
    }
    switch (event->type()) {
    case QEvent::Paint: {
        QPainter painter(ui->imageView);
        PaintBoard(painter, ui->imageView->rect());
        return true;
    }
    case QEvent::Wheel:
        HandleWheel(static_cast<QWheelEvent *>(event));
        return true;
    case QEvent::MouseButtonPress:
        HandleMousePress(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::MouseMove:
        HandleMouseMove(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::MouseButtonRelease:
        HandleMouseRelease(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::DragEnter: {
        auto *drag = static_cast<QDragEnterEvent *>(event);
        if (ReferenceWindowIo::CanAccept(drag->mimeData())) {
            drag->acceptProposedAction();
            return true;
        }
        break;
    }
    case QEvent::DragMove: {
        auto *move = static_cast<QDragMoveEvent *>(event);
        if (ReferenceWindowIo::CanAccept(move->mimeData())) {
            move->acceptProposedAction();
            return true;
        }
        break;
    }
    case QEvent::Drop: {
        auto *drop = static_cast<QDropEvent *>(event);
        if (ReferenceWindowIo::CanAccept(drop->mimeData())) {
            DropMimeData(drop->mimeData(), drop->position());
            drop->acceptProposedAction();
            return true;
        }
        break;
    }
    case QEvent::Leave:
        HideLoupe();
        UpdateHoverCursor();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void reference_window::dragEnterEvent(QDragEnterEvent *event)
{
    if (ReferenceWindowIo::CanAccept(event->mimeData())) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void reference_window::dropEvent(QDropEvent *event)
{
    if (ReferenceWindowIo::CanAccept(event->mimeData())) {
        DropMimeData(event->mimeData(), ui->imageView->mapFrom(this, event->position()));
        event->acceptProposedAction();
        return;
    }
    QWidget::dropEvent(event);
}

void reference_window::hideEvent(QHideEvent *event)
{
    if (library_ && !event->spontaneous()) {   // espontâneo = minimizada, não fechada
        library_->close();
    }
    QWidget::hideEvent(event);
}

void reference_window::closeEvent(QCloseEvent *event)
{
    SetPickMode(false);
    HideLoupe();
    emit windowClosed();
    QWidget::closeEvent(event);
}
