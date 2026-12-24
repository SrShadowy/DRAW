#include "pressure_test_pad.hpp"
#include "../../brush/pressure_curve.hpp"
#include "../common/ui_text.hpp"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabletEvent>

namespace Draw {

namespace {

constexpr int kMaxWidthPx = 24;   // espessura com pressão ajustada 1
constexpr int kMinWidthPx = 1;
constexpr int kHintWidthPx = 360;
constexpr int kHintHeightPx = 140;
constexpr int kStrokeGray = 30;
constexpr int kPaperGray = 250;

double WidthFor(double adjusted) {
    return kMinWidthPx + adjusted * (kMaxWidthPx - kMinWidthPx);
}

} // namespace

PressureTestPad::PressureTestPad(QWidget* parent)
    : QWidget(parent), curve_(DefaultPressureCurve()) {
    setAttribute(Qt::WA_TabletTracking, false);
    setMinimumHeight(kHintHeightPx);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip(UiText::tr("Risque aqui com a caneta para sentir a curva. Nada vai para o desenho."));
}

QSize PressureTestPad::sizeHint() const {
    return QSize(kHintWidthPx, kHintHeightPx);
}

void PressureTestPad::SetCurve(const std::vector<CurvePoint>& curve) {
    curve_ = curve;
}

void PressureTestPad::Clear() {
    image_.fill(QColor(kPaperGray, kPaperGray, kPaperGray));
    drawing_ = false;
    update();
}

void PressureTestPad::PenAt(QPointF pos, double raw_pressure, bool pressed) {
    const double adjusted = ApplyPressureCurve(curve_, raw_pressure);
    emit pressureSampled(raw_pressure, adjusted);
    if (!pressed) {
        PenUp();
        return;
    }
    StrokeTo(pos, adjusted);
}

void PressureTestPad::StrokeTo(QPointF pos, double adjusted) {
    const double width = WidthFor(adjusted);
    if (drawing_ && !image_.isNull()) {
        // Segmento como trapézio arredondado: espessura do último ponto até a deste.
        QPainter painter(&image_);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(kStrokeGray, kStrokeGray, kStrokeGray));
        const QLineF segment(last_pos_, pos);
        QLineF normal = segment.normalVector();
        if (normal.length() > 0) {
            normal.setLength(1);
            const QPointF n = normal.p2() - normal.p1();
            QPainterPath path;
            path.moveTo(last_pos_ + n * (last_width_ / 2));
            path.lineTo(pos + n * (width / 2));
            path.lineTo(pos - n * (width / 2));
            path.lineTo(last_pos_ - n * (last_width_ / 2));
            path.closeSubpath();
            painter.drawPath(path);
        }
        painter.drawEllipse(pos, width / 2, width / 2);
        update();
    }
    drawing_ = true;
    last_pos_ = pos;
    last_width_ = width;
}

void PressureTestPad::PenUp() {
    drawing_ = false;
}

void PressureTestPad::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.drawImage(0, 0, image_);
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

void PressureTestPad::resizeEvent(QResizeEvent*) {
    QImage grown(size(), QImage::Format_RGB32);
    grown.fill(QColor(kPaperGray, kPaperGray, kPaperGray));
    if (!image_.isNull()) {
        QPainter painter(&grown);
        painter.drawImage(0, 0, image_);
    }
    image_ = grown;
}

void PressureTestPad::tabletEvent(QTabletEvent* event) {
    const bool pressed = event->type() != QEvent::TabletRelease && event->pressure() > 0;
    PenAt(event->position(), event->pressure(), pressed);
    event->accept();
}

void PressureTestPad::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        StrokeTo(event->position(), 1);
    }
}

void PressureTestPad::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton) {
        StrokeTo(event->position(), 1);
    }
}

void PressureTestPad::mouseReleaseEvent(QMouseEvent*) {
    PenUp();
}

} // namespace Draw
