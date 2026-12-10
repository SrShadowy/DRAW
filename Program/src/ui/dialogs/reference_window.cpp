#include "reference_window.h"
#include "ui_reference_window.h"

#include <QCloseEvent>
#include <QColor>
#include <QEvent>
#include <QFileDialog>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

} // namespace

reference_window::reference_window(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::reference_window)
{
    ui->setupUi(this);
    setWindowFlag(Qt::Window, true);
    ui->imageView->installEventFilter(this);
    ConnectButtons();
}

reference_window::~reference_window()
{
    delete ui;
}

void reference_window::ConnectButtons()
{
    connect(ui->btnOpen, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Imagem de referência"), {},
            QStringLiteral("Imagens (*.png *.jpg *.jpeg *.bmp *.ppm);;Todos os arquivos (*)"));
        if (path.isEmpty()) {
            return;
        }
        const QImage loaded(path);
        if (!loaded.isNull()) {
            SetImage(loaded);
        }
    });
    connect(ui->btnZoomOut, &QPushButton::clicked, this, [this]() { SetZoom(zoom_ / kZoomStep); });
    connect(ui->btnZoomIn, &QPushButton::clicked, this, [this]() { SetZoom(zoom_ * kZoomStep); });
    connect(ui->btnRotateCcw, &QPushButton::clicked, this,
            [this]() { SetRotationDegrees(rotation_deg_ - kRotationStepDeg); });
    connect(ui->btnRotateCw, &QPushButton::clicked, this,
            [this]() { SetRotationDegrees(rotation_deg_ + kRotationStepDeg); });
    connect(ui->btnPick, &QPushButton::toggled, this, &reference_window::SetPickMode);
    connect(ui->btnClose, &QPushButton::clicked, this, &QWidget::close);
}

void reference_window::SetImage(const QImage &image)
{
    image_ = image;
    zoom_ = 1.0;
    rotation_deg_ = 0.0;
    ui->imageView->update();
}

void reference_window::SetZoom(double zoom)
{
    zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom);
    ui->imageView->update();
}

void reference_window::SetRotationDegrees(double degrees)
{
    double norm = std::fmod(degrees, 360.0);
    if (norm > 180.0) {
        norm -= 360.0;
    } else if (norm <= -180.0) {
        norm += 360.0;
    }
    rotation_deg_ = norm;
    ui->imageView->update();
}

void reference_window::SetPickMode(bool on) noexcept
{
    pick_mode_ = on;
    if (ui->btnPick->isChecked() != on) {
        const QSignalBlocker block(ui->btnPick);
        ui->btnPick->setChecked(on);
    }
    ui->imageView->setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
}

QRect reference_window::ImageArea() const noexcept
{
    return ui->imageView->rect();
}

QPointF reference_window::ImagePointAt(const QPointF &view_pos) const noexcept
{
    const QPointF center(static_cast<double>(ui->imageView->width()) * 0.5,
                         static_cast<double>(ui->imageView->height()) * 0.5);
    const QPointF delta = view_pos - center;
    const double rad = -rotation_deg_ * kDegToRad;
    const double cos_a = std::cos(rad);
    const double sin_a = std::sin(rad);
    const double x = (delta.x() * cos_a - delta.y() * sin_a) / zoom_;
    const double y = (delta.x() * sin_a + delta.y() * cos_a) / zoom_;
    return QPointF(x + static_cast<double>(image_.width()) * 0.5,
                   y + static_cast<double>(image_.height()) * 0.5);
}

void reference_window::PickColorAt(const QPointF &view_pos)
{
    if (image_.isNull()) {
        return;
    }
    const QPointF p = ImagePointAt(view_pos);
    if (p.x() < 0 || p.y() < 0 || p.x() >= image_.width() || p.y() >= image_.height()) {
        return;
    }
    const QColor c = image_.pixelColor(static_cast<int>(p.x()), static_cast<int>(p.y()));
    emit colorPicked(Draw::Color32(static_cast<uint8_t>(c.red()), static_cast<uint8_t>(c.green()),
                                   static_cast<uint8_t>(c.blue()), static_cast<uint8_t>(c.alpha())));
}

void reference_window::PaintImage(QPainter &painter, const QRect &area)
{
    painter.fillRect(area, QColor(38, 38, 38));
    if (image_.isNull()) {
        painter.setPen(QColor(180, 180, 180));
        painter.drawText(area, Qt::AlignCenter,
                         QStringLiteral("Abrir uma imagem para usar como referência"));
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.save();
    const QPointF center = area.center();
    painter.translate(center);
    painter.rotate(rotation_deg_);
    painter.scale(zoom_, zoom_);
    painter.drawImage(QPointF(-static_cast<double>(image_.width()) * 0.5,
                              -static_cast<double>(image_.height()) * 0.5), image_);
    painter.restore();
}

bool reference_window::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != ui->imageView) {
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() == QEvent::Paint) {
        QPainter painter(ui->imageView);
        PaintImage(painter, ui->imageView->rect());
        return true;
    }
    if (event->type() == QEvent::Wheel) {
        auto *wheel = static_cast<QWheelEvent *>(event);
        const int delta = wheel->angleDelta().y();
        if (delta != 0) {   // rolagem horizontal (touchpad) não mexe no zoom
            SetZoom(zoom_ * (delta > 0 ? kZoomStep : 1.0 / kZoomStep));
        }
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (pick_mode_ && mouse->button() == Qt::LeftButton) {
            PickColorAt(mouse->pos());
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void reference_window::closeEvent(QCloseEvent *event)
{
    SetPickMode(false);
    emit windowClosed();
    QWidget::closeEvent(event);
}
