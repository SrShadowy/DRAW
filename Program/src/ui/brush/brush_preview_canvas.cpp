#include "brush_preview_canvas.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>
#include <algorithm>

namespace Draw {

namespace {

constexpr double kPreviewDpi = 300;
constexpr double kMaxSimulatedTiltDeg = 90;   // F21b: caneta deitada
constexpr int kCheckerCell = 8;
constexpr int kStripeWidth = 80;
const Color32 kWhite(255, 255, 255, 255);
const Color32 kMidGray(128, 128, 128, 255);
// Faixas para testar mistura: vermelho, amarelo, azul, verde, branco, preto (repetem).
const Color32 kStripes[] = {Color32(220, 40, 40, 255), Color32(245, 210, 40, 255), Color32(40, 80, 210, 255),
                            Color32(40, 170, 80, 255), Color32(250, 250, 250, 255), Color32(25, 25, 25, 255)};
const QColor kCheckerLight(235, 235, 235);
const QColor kCheckerDark(200, 200, 200);
const QColor kFrame(140, 140, 140);

Color32 BackgroundAt(BrushPreviewCanvas::Background bg, int x) {
    switch (bg) {
        case BrushPreviewCanvas::Background::White: return kWhite;
        case BrushPreviewCanvas::Background::Gray: return kMidGray;
        case BrushPreviewCanvas::Background::Stripes:
            return kStripes[(x / kStripeWidth) % static_cast<int>(std::size(kStripes))];
        case BrushPreviewCanvas::Background::Transparent: break;
    }
    return Color32::Transparent();
}

} // namespace

BrushPreviewCanvas::BrushPreviewCanvas(QWidget* parent)
    : QWidget(parent), canvas_(std::make_unique<Canvas>(kCanvasWidth, kCanvasHeight, kPreviewDpi)) {
    setMinimumSize(kCanvasWidth / 2, kCanvasHeight / 2);
    setCursor(Qt::CrossCursor);
    engine_.SetStabilizerLevel(0);   // o teste mostra o traço cru (o estabilizador é da ferramenta)
    engine_.SetActiveColor(Color32(20, 20, 20, 255));
    PaintBackground();
}

void BrushPreviewCanvas::SetParams(const BrushParams& params) {
    engine_.SetParams(params);
}

void BrushPreviewCanvas::SetInkColor(Color32 color) {
    engine_.SetActiveColor(color);
}

void BrushPreviewCanvas::SetBackground(Background background) {
    background_ = background;
    Clear();
}

void BrushPreviewCanvas::SetSimulatedPressure(double pressure) {
    simulated_pressure_ = std::clamp<double>(pressure, 0, 1);
    update();
}

void BrushPreviewCanvas::SetSimulatedTiltDegrees(double degrees) {
    simulated_tilt_deg_ = std::clamp<double>(degrees, 0, kMaxSimulatedTiltDeg);
    update();
}

void BrushPreviewCanvas::Clear() {
    canvas_ = std::make_unique<Canvas>(kCanvasWidth, kCanvasHeight, kPreviewDpi);
    PaintBackground();
}

void BrushPreviewCanvas::RepeatLastStroke() {
    const std::vector<StrokePoint> stroke = last_stroke_;
    Clear();
    if (!stroke.empty()) {
        DrawStroke(stroke);
    }
}

void BrushPreviewCanvas::DrawStroke(const std::vector<StrokePoint>& points) {
    if (points.empty()) {
        return;
    }
    engine_.BeginStroke(*canvas_, points.front());
    for (size_t i = 1; i < points.size(); ++i) {
        engine_.UpdateStroke(*canvas_, points[i]);
    }
    engine_.EndStroke(*canvas_);
    engine_.ClearStrokeOldTiles();
    last_stroke_ = points;
    RefreshImage();
}

// Fundo escrito tile a tile (nada de SetPixel por pixel).
void BrushPreviewCanvas::PaintBackground() {
    if (background_ != Background::Transparent) {
        SparseGrid& grid = canvas_->ActiveLayer()->Grid();
        for (int ty = 0; ty * Tile::SIZE < kCanvasHeight; ++ty) {
            for (int tx = 0; tx * Tile::SIZE < kCanvasWidth; ++tx) {
                Tile* tile = grid.GetOrCreateTile(tx, ty);
                Color32* data = tile->Data();
                for (int y = 0; y < Tile::SIZE; ++y) {
                    for (int x = 0; x < Tile::SIZE; ++x) {
                        data[y * Tile::SIZE + x] = BackgroundAt(background_, tx * Tile::SIZE + x);
                    }
                }
                tile->MarkDirty();
            }
        }
    }
    RefreshImage();
}

QImage LayerImage(const Canvas& canvas) {
    const int width = canvas.Width();
    const int height = canvas.Height();
    QImage image(width, height, QImage::Format_RGBA8888);
    image.fill(Qt::transparent);
    const SparseGrid& grid = canvas.GetLayer(0)->Grid();
    for (int ty = 0; ty * Tile::SIZE < height; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < width; ++tx) {
            const Tile* tile = grid.GetTile(tx, ty);
            if (!tile) {
                continue;
            }
            const int x0 = tx * Tile::SIZE;
            const int y0 = ty * Tile::SIZE;
            const int w = std::min(Tile::SIZE, width - x0);
            for (int y = 0; y < Tile::SIZE && y0 + y < height; ++y) {
                auto* dst = reinterpret_cast<Color32*>(image.scanLine(y0 + y)) + x0;
                std::copy_n(tile->Data() + y * Tile::SIZE, w, dst);
            }
        }
    }
    return image;
}

void BrushPreviewCanvas::RefreshImage() {
    image_ = LayerImage(*canvas_);
    update();
}

QRectF BrushPreviewCanvas::ViewRect() const {
    const double scale = std::min(static_cast<double>(width()) / kCanvasWidth,
                                  static_cast<double>(height()) / kCanvasHeight);
    const QSizeF size(kCanvasWidth * scale, kCanvasHeight * scale);
    return QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size);
}

Vec2 BrushPreviewCanvas::ToCanvas(QPointF widget_pos) const {
    const QRectF view = ViewRect();
    const double scale = view.width() / kCanvasWidth;
    return Vec2((widget_pos.x() - view.left()) / scale, (widget_pos.y() - view.top()) / scale);
}

void BrushPreviewCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const QRectF view = ViewRect();
    if (background_ == Background::Transparent) {
        p.save();
        p.setClipRect(view);
        for (int y = 0; y * kCheckerCell < height(); ++y) {
            for (int x = 0; x * kCheckerCell < width(); ++x) {
                p.fillRect(x * kCheckerCell, y * kCheckerCell, kCheckerCell, kCheckerCell,
                           ((x + y) % 2) ? kCheckerDark : kCheckerLight);
            }
        }
        p.restore();
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform, view.width() < kCanvasWidth);
    p.drawImage(view, image_);
    p.setPen(kFrame);
    p.drawRect(view);
}

void BrushPreviewCanvas::Begin(QPointF pos, double pressure, double tilt, double azimuth, double ms) {
    drawing_ = true;
    current_stroke_.clear();
    const StrokePoint pt(ToCanvas(pos), pressure, tilt, azimuth, ms);
    current_stroke_.push_back(pt);
    engine_.BeginStroke(*canvas_, pt);
    RefreshImage();
}

void BrushPreviewCanvas::Move(QPointF pos, double pressure, double tilt, double azimuth, double ms) {
    if (!drawing_) {
        return;
    }
    const StrokePoint pt(ToCanvas(pos), pressure, tilt, azimuth, ms);
    current_stroke_.push_back(pt);
    engine_.UpdateStroke(*canvas_, pt);
    RefreshImage();
}

void BrushPreviewCanvas::End() {
    if (!drawing_) {
        return;
    }
    drawing_ = false;
    engine_.EndStroke(*canvas_);
    engine_.ClearStrokeOldTiles();
    last_stroke_ = current_stroke_;
    RefreshImage();
}

void BrushPreviewCanvas::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        Begin(event->position(), simulated_pressure_, DegToRad(simulated_tilt_deg_), 0,
              static_cast<double>(event->timestamp()));
    }
}

void BrushPreviewCanvas::mouseMoveEvent(QMouseEvent* event) {
    Move(event->position(), simulated_pressure_, DegToRad(simulated_tilt_deg_), 0,
         static_cast<double>(event->timestamp()));
}

void BrushPreviewCanvas::mouseReleaseEvent(QMouseEvent*) {
    End();
}

void BrushPreviewCanvas::tabletEvent(QTabletEvent* event) {
    const double ms = static_cast<double>(event->timestamp());
    const double tilt = DegToRad(std::hypot(event->xTilt(), event->yTilt()));
    const double azimuth = std::atan2(static_cast<double>(event->yTilt()), static_cast<double>(event->xTilt()));
    switch (event->type()) {
        case QEvent::TabletPress:
            Begin(event->position(), event->pressure(), tilt, azimuth, ms);
            break;
        case QEvent::TabletMove:
            Move(event->position(), event->pressure(), tilt, azimuth, ms);
            break;
        default:
            End();
            break;
    }
    event->accept();
}

} // namespace Draw
