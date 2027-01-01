#include "reference_window.h"
#include "reference_window_io.hpp"
#include "ui_reference_window.h"

#include "../references/reference_desk.hpp"
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDialog>
#include <QDropEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>

using Draw::ReferenceBoard;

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
            if (!wheel_gesture_.isValid() || wheel_gesture_.elapsed() > kWheelGestureMs || hit != selected_) {
                undo_.Keep(board_);
            }
            wheel_gesture_.start();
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
        drag_ = Drag::Pan;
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
    // Só quem mexe no quadro leva o teclado: depois de pegar uma cor, o Ctrl+Z ainda é do desenho.
    ui->imageView->setFocus(Qt::MouseFocusReason);
    StartDrag(pos);
}

void reference_window::StartDrag(const QPointF &pos)
{
    if (mode_ == Mode::Scribble) {
        StartScribble(pos);
        return;
    }
    if (mode_ == Mode::Crop && selected_ >= 0) {
        drag_ = Drag::Crop;
        crop_ = QRectF(Draw::ReferenceUvAt(board_.At(static_cast<size_t>(selected_)), BoardPointAt(pos)), QSizeF());
        return;
    }
    drag_moved_ = false;
    last_screen_pos_ = pos;
    last_board_pos_ = BoardPointAt(pos);
    const auto grips = Grips();
    const auto grip = grips ? grips->At(pos) : Draw::ReferenceGrips::Hit{};
    if (grip.kind == Draw::ReferenceGrips::Kind::Corner) {
        const ReferenceBoard::Item &item = board_.At(static_cast<size_t>(selected_));
        drag_ = Drag::Corner;
        anchor_ = Draw::ReferenceCorner(item, (grip.corner + 2) % Draw::ReferenceGrips::kCorners);
        start_reach_ = std::max<double>(1, QLineF(anchor_, last_board_pos_).length());
        start_value_ = item.scale;
        return;
    }
    if (grip.kind == Draw::ReferenceGrips::Kind::Turn) {
        const ReferenceBoard::Item &item = board_.At(static_cast<size_t>(selected_));
        drag_ = Drag::Turn;
        start_value_ = item.rotation_deg;
        start_angle_ = QLineF(item.center, last_board_pos_).angle();
        return;
    }
    const int hit = board_.HitTest(last_board_pos_);
    SelectImage(hit);
    drag_ = hit >= 0 ? Drag::Body : Drag::Pan;
    ui->imageView->setCursor(hit >= 0 ? Qt::SizeAllCursor : Qt::ClosedHandCursor);
}

void reference_window::ContinueDrag(QMouseEvent *mouse)
{
    const QPointF pos = mouse->position();
    if (drag_ == Drag::Pan) {
        pan_ += pos - last_screen_pos_;
        last_screen_pos_ = pos;
        BoardChanged();
        return;
    }
    if (drag_ == Drag::Scribble) {
        board_.ExtendScribble(BoardPointAt(pos));
        BoardChanged();
        return;
    }
    if (drag_ == Drag::Crop) {
        crop_.setBottomRight(Draw::ReferenceUvAt(board_.At(static_cast<size_t>(selected_)), BoardPointAt(pos)));
        ui->imageView->update();
        return;
    }
    if (!drag_moved_) {
        if (QLineF(pos, last_screen_pos_).length() < kDragStartPx) {
            return;
        }
        drag_moved_ = true;
        undo_.Keep(board_);
        RefreshButtons();
    }
    const auto index = static_cast<size_t>(selected_);
    const QPointF now = BoardPointAt(pos);
    if (drag_ == Drag::Body) {
        board_.Move(index, now - last_board_pos_);
        last_board_pos_ = now;
        CarryOutside(mouse->globalPosition());
    } else if (drag_ == Drag::Corner) {
        board_.Scale(index, start_value_ * QLineF(anchor_, now).length() / start_reach_, anchor_);
    } else {
        // O QLineF conta o ângulo ao contrário do giro da imagem.
        const double turned = start_angle_ - QLineF(board_.At(index).center, now).angle();
        board_.Rotate(index, Draw::SnapReferenceTurn(Draw::NormalizeReferenceAngle(start_value_ + turned),
                                                     mouse->modifiers().testFlag(Qt::ShiftModifier)));
    }
    BoardChanged();
}

void reference_window::HandleMouseMove(QMouseEvent *mouse)
{
    if (picking_) {
        PreviewColorAt(mouse->position());
        return;
    }
    if (drag_ != Drag::None) {
        ContinueDrag(mouse);
        return;
    }
    TellDetail(mouse->position());
    if (pick_mode_ || PickKeyHeld(mouse->modifiers())) {
        ShowLoupeAt(mouse->position());
    } else {
        HideLoupe();
    }
    UpdateHoverCursor();
}

void reference_window::HandleMouseRelease(QMouseEvent *mouse)
{
    if (mouse->button() == Qt::LeftButton && picking_ && picking_color_) {
        emit colorPicked(*picking_color_);   // só a cor final entra nas recentes
    }
    if (mouse->button() == Qt::LeftButton || mouse->button() == Qt::MiddleButton) {
        const bool cropped = drag_ == Drag::Crop;
        if (desk_ && desk_->Carrying()) {
            desk_->DropCarried(true);
            board_.Remove(static_cast<size_t>(selected_));   // mudou de lugar; o desfazer já foi guardado ao apertar
            selected_ = -1;
            BoardChanged();
        }
        ForgetGestures();
        if (cropped) {
            FinishCrop();
        }
        RefreshButtons();
        RefreshItemBar();
    }
    UpdateHoverCursor();
}

void reference_window::ForgetGestures()
{
    picking_ = false;
    color_before_pick_.reset();
    drag_ = Drag::None;
    wheel_gesture_.invalidate();
}

// Numa imagem, vê de perto; no fundo, volta a ver tudo.
void reference_window::HandleDoubleClick(QMouseEvent *mouse)
{
    if (mouse->button() != Qt::LeftButton || mode_ != Mode::None || pick_mode_ || PickKeyHeld(mouse->modifiers())) {
        HandleMousePress(mouse);
        return;
    }
    const int hit = board_.HitTest(BoardPointAt(mouse->position()));
    if (hit < 0) {
        FitToView();
        return;
    }
    SelectImage(hit);
    if (board_.At(static_cast<size_t>(selected_)).IsNote()) {
        WriteNote();
        return;
    }
    FitImage(static_cast<size_t>(selected_));
}

void reference_window::HandleKey(const QKeyEvent &key)
{
    if (key.matches(QKeySequence::Undo)) {
        Undo();
    } else if (key.matches(QKeySequence::Redo)) {
        Redo();
    } else if (key.matches(QKeySequence::Paste)) {
        PasteFromClipboard();
    } else {
        RemoveSelectedImage();
    }
}

void reference_window::UpdateHoverCursor()
{
    if (pick_mode_ || PickKeyHeld(QGuiApplication::queryKeyboardModifiers())) {
        ui->imageView->setCursor(Qt::CrossCursor);
        return;
    }
    if (mode_ != Mode::None) {
        ui->imageView->setCursor(mode_ == Mode::Scribble ? Qt::PointingHandCursor : Qt::CrossCursor);
        return;
    }
    const QPoint pos = ui->imageView->mapFromGlobal(QCursor::pos());
    const auto grips = Grips();
    if (const auto grip = grips ? grips->At(pos) : Draw::ReferenceGrips::Hit{};
        grip.kind != Draw::ReferenceGrips::Kind::None) {
        const bool falling = grip.corner % 2 == 0;
        ui->imageView->setCursor(grip.kind == Draw::ReferenceGrips::Kind::Turn ? Qt::PointingHandCursor
                                 : falling ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
        return;
    }
    const bool over_image = ui->imageView->rect().contains(pos) &&
                            board_.HitTest(BoardPointAt(pos)) >= 0;
    ui->imageView->setCursor(over_image ? Qt::SizeAllCursor : Qt::OpenHandCursor);
}

void reference_window::RotateSelectedOrBoard(double degrees)
{
    if (selected_ >= 0) {
        undo_.Keep(board_);
        const auto index = static_cast<size_t>(selected_);
        board_.Rotate(index, board_.At(index).rotation_deg + degrees);
        RefreshButtons();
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
        PaintBoard(painter);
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
    case QEvent::MouseButtonDblClick:
        HandleDoubleClick(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::ContextMenu: {
        const auto *menu = static_cast<QContextMenuEvent *>(event);
        if (const int hit = board_.HitTest(BoardPointAt(menu->pos())); hit >= 0) {
            SelectImage(hit);
        }
        ShowBoardMenu(menu->pos(), menu->globalPos());
        return true;
    }
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress: {
        const auto &key = *static_cast<QKeyEvent *>(event);
        if (!Draw::OwnsReferenceKey(key)) {
            break;
        }
        event->accept();   // no ShortcutOverride, é o que impede o atalho do menu
        if (event->type() == QEvent::KeyPress) {
            HandleKey(key);
        }
        return true;
    }
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::Drop:
        if (HandleDrop(event)) {
            return true;
        }
        break;
    case QEvent::Leave:
        HideLoupe();
        UpdateHoverCursor();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

bool reference_window::HandleDrop(QEvent *event)
{
    auto *drop = static_cast<QDropEvent *>(event);   // entrar e andar também são QDropEvent
    if (!ReferenceWindowIo::CanAccept(drop->mimeData())) {
        return false;
    }
    if (event->type() == QEvent::Drop) {
        DropMimeData(drop->mimeData(), drop->position());
    }
    drop->acceptProposedAction();
    return true;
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
    HideLoupe();   // com a janela presa, a lupa é filha da principal e ficaria na tela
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
