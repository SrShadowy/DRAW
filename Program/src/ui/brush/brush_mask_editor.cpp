#include "brush_mask_editor.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr int kChannelMax = 255;
constexpr double kPercent = 100;
constexpr int kTileRepeat = 2;          // textura: 2×2 cópias na tela
constexpr double kStampSpacing = 4;     // um carimbo a cada raio / isto
constexpr double kSoftEdge = 2;         // borda macia: últimos raio / isto px
constexpr int kViewMargin = 8;
constexpr double kPixelCenter = 0.5;
const QColor kPaper(255, 255, 255);
const QColor kFrame(140, 140, 140);

int Wrap(int v, int n) {
    const int m = v % n;
    return m < 0 ? m + n : m;
}

} // namespace

BrushMaskEditor::BrushMaskEditor(QWidget* parent) : QWidget(parent) {
    setMinimumSize(160, 160);
    setAttribute(Qt::WA_TabletTracking, false);
    setCursor(Qt::CrossCursor);
}

void BrushMaskEditor::SetTiled(bool tiled) {
    tiled_ = tiled;
    update();
}

void BrushMaskEditor::SetMask(int width, int height, std::vector<uint8_t> mask) {
    if (width <= 0 || height <= 0 || mask.size() < static_cast<size_t>(width) * static_cast<size_t>(height)) {
        return;
    }
    width_ = width;
    height_ = height;
    mask_ = std::move(mask);
    mask_.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
    RebuildImage();
}

void BrushMaskEditor::ClearMask() {
    width_ = 0;
    height_ = 0;
    mask_.clear();
    image_ = QImage();
    update();
}

void BrushMaskEditor::Fill(uint8_t value) {
    std::fill(mask_.begin(), mask_.end(), value);
    RebuildImage();
    emit maskChanged();
}

void BrushMaskEditor::Invert() {
    for (uint8_t& v : mask_) {
        v = static_cast<uint8_t>(kChannelMax - v);
    }
    RebuildImage();
    emit maskChanged();
}

void BrushMaskEditor::SetBrush(double radius_px, int opacity_percent, bool erase, bool mirror) {
    radius_px_ = std::max<double>(1, radius_px);
    opacity_ = std::clamp<double>(opacity_percent / kPercent, 0, 1);
    erase_ = erase;
    mirror_ = mirror;
}

void BrushMaskEditor::PaintSegment(Vec2 from, Vec2 to, double pressure) {
    if (!HasMask()) {
        return;
    }
    const double step = std::max<double>(1, radius_px_ / kStampSpacing);
    const double length = (to - from).Length();
    const int count = std::max(1, static_cast<int>(std::ceil(length / step)));
    for (int i = 1; i <= count; ++i) {
        StampAt(from + (to - from) * (static_cast<double>(i) / count), pressure);
    }
    RebuildImage();
    emit maskChanged();
}

void BrushMaskEditor::StampAt(Vec2 center, double pressure) {
    const double alpha = opacity_ * std::clamp<double>(pressure, 0, 1);
    StampOnce(center, alpha);
    if (mirror_) {
        StampOnce(Vec2(width_ - center.x, center.y), alpha);
    }
}

// Disco macio: alfa cheio no miolo, cai a zero na borda. Pintar soma tinta (over), apagar tira.
void BrushMaskEditor::StampOnce(Vec2 center, double alpha) {
    const double r = radius_px_;
    const double soft = std::max<double>(1, r / kSoftEdge);
    const int x0 = static_cast<int>(std::floor(center.x - r));
    const int x1 = static_cast<int>(std::ceil(center.x + r));
    const int y0 = static_cast<int>(std::floor(center.y - r));
    const int y1 = static_cast<int>(std::ceil(center.y + r));
    for (int y = y0; y <= y1; ++y) {
        if (!tiled_ && (y < 0 || y >= height_)) {
            continue;
        }
        const int my = tiled_ ? Wrap(y, height_) : y;
        for (int x = x0; x <= x1; ++x) {
            if (!tiled_ && (x < 0 || x >= width_)) {
                continue;
            }
            const double d = std::hypot(x + kPixelCenter - center.x, y + kPixelCenter - center.y);
            if (d > r) {
                continue;
            }
            const double a = alpha * std::clamp<double>((r - d) / soft, 0, 1);
            uint8_t& v = mask_[static_cast<size_t>(my) * static_cast<size_t>(width_) +
                               static_cast<size_t>(tiled_ ? Wrap(x, width_) : x)];
            const double target = erase_ ? 0 : kChannelMax;
            v = static_cast<uint8_t>(std::lround(v + (target - v) * a));
        }
    }
}

void BrushMaskEditor::RebuildImage() {
    if (!HasMask()) {
        image_ = QImage();
        update();
        return;
    }
    image_ = QImage(width_, height_, QImage::Format_Grayscale8);
    for (int y = 0; y < height_; ++y) {
        uchar* row = image_.scanLine(y);
        const uint8_t* src = mask_.data() + static_cast<size_t>(y) * static_cast<size_t>(width_);
        for (int x = 0; x < width_; ++x) {
            row[x] = static_cast<uchar>(kChannelMax - src[x]);
        }
    }
    update();
}

QRectF BrushMaskEditor::ViewRect() const {
    const int repeat = tiled_ ? kTileRepeat : 1;
    const QRectF area = QRectF(rect()).adjusted(kViewMargin, kViewMargin, -kViewMargin, -kViewMargin);
    if (!HasMask() || area.isEmpty()) {
        return {};
    }
    const double scale = std::min(area.width() / (width_ * repeat), area.height() / (height_ * repeat));
    const QSizeF size(width_ * repeat * scale, height_ * repeat * scale);
    return QRectF(area.center() - QPointF(size.width() / 2, size.height() / 2), size);
}

Vec2 BrushMaskEditor::ToMask(QPointF widget_pos) const {
    const QRectF view = ViewRect();
    const int repeat = tiled_ ? kTileRepeat : 1;
    const double scale = view.width() / (width_ * repeat);
    return Vec2((widget_pos.x() - view.left()) / scale, (widget_pos.y() - view.top()) / scale);
}

void BrushMaskEditor::paintEvent(QPaintEvent*) {
    QPainter p(this);
    if (!HasMask()) {
        p.setPen(kFrame);
        p.drawText(rect(), Qt::AlignCenter, tr("Sem máscara. Use \"Nova...\" ou \"Importar imagem...\"."));
        return;
    }
    const QRectF view = ViewRect();
    p.fillRect(view, kPaper);
    const int repeat = tiled_ ? kTileRepeat : 1;
    const double cell_w = view.width() / repeat;
    const double cell_h = view.height() / repeat;
    for (int ty = 0; ty < repeat; ++ty) {
        for (int tx = 0; tx < repeat; ++tx) {
            p.drawImage(QRectF(view.left() + tx * cell_w, view.top() + ty * cell_h, cell_w, cell_h), image_);
        }
    }
    p.setPen(kFrame);
    p.drawRect(view);
}

void BrushMaskEditor::PointerDown(QPointF pos, double pressure) {
    if (!HasMask()) {
        return;
    }
    drawing_ = true;
    last_ = ToMask(pos);
    PaintSegment(last_, last_, pressure);
}

void BrushMaskEditor::PointerMove(QPointF pos, double pressure) {
    if (!drawing_) {
        return;
    }
    const Vec2 now = ToMask(pos);
    PaintSegment(last_, now, pressure);
    last_ = now;
}

void BrushMaskEditor::PointerUp() {
    drawing_ = false;
}

void BrushMaskEditor::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        PointerDown(event->position(), 1);
    }
}

void BrushMaskEditor::mouseMoveEvent(QMouseEvent* event) {
    PointerMove(event->position(), 1);
}

void BrushMaskEditor::mouseReleaseEvent(QMouseEvent*) {
    PointerUp();
}

void BrushMaskEditor::tabletEvent(QTabletEvent* event) {
    switch (event->type()) {
        case QEvent::TabletPress:
            PointerDown(event->position(), event->pressure());
            break;
        case QEvent::TabletMove:
            PointerMove(event->position(), event->pressure());
            break;
        default:
            PointerUp();
            break;
    }
    event->accept();
}

} // namespace Draw
