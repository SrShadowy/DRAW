#include "creator_stage.hpp"

#include "creator_look.hpp"
#include "creator_model.hpp"
#include "edit_overlay.hpp"
#include "../interface/live_shell.hpp"
#include "../main_window/startmain.h"
#include <QPainter>

namespace Draw::Creator {

namespace {

constexpr int kMarginPx = 18;
constexpr int kPickerRoomPx = 74;    // embaixo: o seletor de tela
constexpr int kOutOfSightPx = 64;
constexpr int kPictureDelayMs = 25;
constexpr int kSettleMs = 260;       // o desenho e as miniaturas das camadas chegam um pouco depois
constexpr double kDrawingShare = 0.94;
constexpr double kSameZoom = 0.001;   // diferença que não se vê: não recentra à toa

} // namespace

Stage::Stage(Model& model, StartMain& draw, Draw::Zones::LiveShell& shell, QWidget* parent)
    : QWidget(parent), draw_(draw), shell_(shell) {
    setObjectName(QStringLiteral("creatorStage"));
    draw_.setParent(this, Qt::Widget);
    draw_.show();
    overlay_ = new EditOverlay(model, draw, shell, this);
    picture_timer_.setSingleShot(true);
    picture_timer_.setInterval(kPictureDelayMs);
    settle_timer_.setSingleShot(true);
    settle_timer_.setInterval(kSettleMs);
    connect(&picture_timer_, &QTimer::timeout, this, &Stage::TakePicture);
    connect(&settle_timer_, &QTimer::timeout, this, &Stage::TakePicture);
    connect(&model, &Model::changed, this, &Stage::Refresh);
    connect(&shell, &Draw::Zones::LiveShell::laidOut, this, &Stage::Refresh);
}

void Stage::SetScreen(const QSize& screen) {
    screen_ = screen;
    Arrange();
}

void Stage::SetTesting(bool on) {
    testing_ = on;
    overlay_->setVisible(!on);
    Arrange();
}

void Stage::Refresh() {
    if (!testing_) {
        picture_timer_.start();
        settle_timer_.start();
    }
}

void Stage::Arrange() {
    if (screen_.isEmpty()) {
        return;
    }
    const QRect room = rect().adjusted(kMarginPx, kMarginPx, -kMarginPx, -kPickerRoomPx);
    if (testing_) {
        // Do tamanho de verdade; tela maior que o espaço daqui fica do tamanho do espaço.
        const QSize size = screen_.boundedTo(room.size());
        draw_.setGeometry(QRect(room.center() - QPoint(size.width() / 2, size.height() / 2), size));
        draw_.raise();
        FitDrawing();
        return;
    }
    draw_.setGeometry(QRect(QPoint(0, height() + kOutOfSightPx), screen_));
    QSize shown = screen_.scaled(room.size(), Qt::KeepAspectRatio);
    shown = shown.boundedTo(screen_);
    overlay_->setGeometry(QRect(room.center() - QPoint(shown.width() / 2, shown.height() / 2), shown));
    overlay_->raise();
    FitDrawing();
    Refresh();
}

// O desenho de exemplo inteiro à vista, com um respiro em volta.
void Stage::FitDrawing() {
    Draw::CanvasWidget& canvas = *draw_.GetCanvasWidget();
    const std::shared_ptr<Draw::Canvas> drawing = draw_.ActiveCanvas();
    if (!drawing || canvas.width() < 2 || canvas.height() < 2) {
        return;
    }
    const double zoom = std::min(static_cast<double>(canvas.width()) / drawing->Width(),
                                 static_cast<double>(canvas.height()) / drawing->Height()) * kDrawingShare;
    if (std::abs(zoom - canvas.ViewportZoom()) > kSameZoom) {
        canvas.ZoomReset();   // de volta ao centro
        canvas.SetZoom(static_cast<float>(zoom));
    }
}

void Stage::TakePicture() {
    if (testing_) {
        return;
    }
    FitDrawing();
    overlay_->SetPicture(draw_.grab());
}

void Stage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    Arrange();
}

void Stage::paintEvent(QPaintEvent*) {
    QPainter(this).fillRect(rect(), QColor(Look::kDesk));
}

} // namespace Draw::Creator
