#include "brush_stroke_thumbnail.hpp"
#include "brush_preview_canvas.hpp"
#include "../theme/live_theme.hpp"
#include "../../brush/brush_engine.hpp"
#include "../../core/canvas/canvas.hpp"

#include <QPainter>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

constexpr int kDebounceMs = 40;
constexpr int kCompactReduction = 2;
constexpr double kThumbDpi = 72;
constexpr double kMinShownSize = 3;
constexpr int kStripMargin = 24;      // a fita não encosta nas bordas
constexpr int kStripPoints = 90;
constexpr double kStripWave = static_cast<double>(5) / 2;   // voltas do S (em π)
constexpr double kPointIntervalMs = 8;
constexpr int kStripePx = 24;
constexpr int kGap = 8;
constexpr int kLabelHeight = 16;
constexpr double kPressureFloor = 0;
const Color32 kWhite(255, 255, 255, 255);
const Color32 kGray(150, 150, 150, 255);
const Color32 kStripes[] = {Color32(220, 40, 40, 255), Color32(245, 210, 40, 255), Color32(40, 80, 210, 255),
                            Color32(40, 170, 80, 255)};
const QColor kFrame(120, 120, 120);
const QColor kText(170, 170, 170);

// Fundo conforme o modo: o dedo e o desfoque precisam de cor para arrastar; a borracha, de algo para apagar.
Color32 BackgroundAt(BrushPaintMode mode, int x) {
    if (mode == BrushPaintMode::Smudge || mode == BrushPaintMode::Blur) {
        return kStripes[(x / kStripePx) % static_cast<int>(std::size(kStripes))];
    }
    return mode == BrushPaintMode::Eraser ? kGray : kWhite;
}

void FillBackground(Canvas& canvas, BrushPaintMode mode) {
    SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int ty = 0; ty * Tile::SIZE < canvas.Height(); ++ty) {
        for (int tx = 0; tx * Tile::SIZE < canvas.Width(); ++tx) {
            Color32* data = grid.GetOrCreateTile(tx, ty)->Data();
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    data[y * Tile::SIZE + x] = BackgroundAt(mode, tx * Tile::SIZE + x);
                }
            }
        }
    }
}

QImage Render(const BrushParams& params, Color32 ink, int width, int height, const std::vector<StrokePoint>& path) {
    Canvas canvas(width, height, kThumbDpi);
    FillBackground(canvas, params.mode);
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(ink);
    engine.BeginStroke(canvas, path.front());
    for (size_t i = 1; i < path.size(); ++i) {
        engine.UpdateStroke(canvas, path[i]);
    }
    engine.EndStroke(canvas);
    return LayerImage(canvas);
}

} // namespace

BrushStrokeThumbnail::BrushStrokeThumbnail(QWidget* parent) : QWidget(parent) {
    debounce_.setSingleShot(true);
    debounce_.setInterval(kDebounceMs);
    connect(&debounce_, &QTimer::timeout, this, [this]() {
        if (reduction_ > 1 && !isVisible()) {
            stale_ = true;   // a da paleta segue todo ajuste do pincel: escondida, não gasta nada
            return;
        }
        RenderNow();
    });
    setMinimumHeight(kStripHeight + kLabelHeight);
}

QSize BrushStrokeThumbnail::sizeHint() const {
    return QSize(DabSide() + kGap + StripWidth(), StripHeight() + kLabelHeight);
}

void BrushStrokeThumbnail::SetCompact() {
    reduction_ = kCompactReduction;
    setFixedHeight(StripHeight() + kLabelHeight);
}

void BrushStrokeThumbnail::SetCaption(const QString& caption) {
    caption_ = caption;
    update();
}

void BrushStrokeThumbnail::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (stale_) {
        debounce_.start();
    }
}

void BrushStrokeThumbnail::SetParams(const BrushParams& params) {
    params_ = params;
    debounce_.start();
}

void BrushStrokeThumbnail::SetInkColor(Color32 color) {
    ink_ = color;
    debounce_.start();
}

void BrushStrokeThumbnail::RenderNow() {
    debounce_.stop();
    stale_ = false;
    const int margin = kStripMargin / reduction_;
    BrushParams shown = params_;
    // Tamanho que cabe na miniatura (a fita tem altura StripHeight(); o carimbo, DabSide()).
    shown_size_ = std::clamp(params_.size, kMinShownSize, static_cast<double>(StripHeight() - margin));
    shown.size = shown_size_;
    shown.airbrush = false;   // a miniatura não tem tempo parado

    const double c = static_cast<double>(DabSide()) / 2;
    if (UsesRibbon(shown)) {
        // Fita: um ponto não desenha nada; um trecho reto com pressão cheia mostra a tira.
        dab_ = Render(shown, ink_, DabSide(), DabSide(),
                      {StrokePoint(Vec2(0, c), 1, 0, 0, 1), StrokePoint(Vec2(DabSide(), c), 1, 0, 0, 1 + kPointIntervalMs)});
    } else {
        dab_ = Render(shown, ink_, DabSide(), DabSide(), {StrokePoint(Vec2(c, c), 1, 0, 0, 1)});
    }

    std::vector<StrokePoint> path;
    for (int i = 0; i <= kStripPoints; ++i) {
        const double t = static_cast<double>(i) / kStripPoints;
        const double x = margin + t * (StripWidth() - 2 * margin);
        const double mid = static_cast<double>(StripHeight()) / 2;
        const double y = mid + (mid - margin) * std::sin(t * kStripWave * std::numbers::pi);
        const double pressure = std::max(kPressureFloor, std::sin(t * std::numbers::pi));   // 0 → 1 → 0
        path.emplace_back(Vec2(x, y), pressure, 0, 0, 1 + i * kPointIntervalMs);
    }
    strip_ = Render(shown, ink_, StripWidth(), StripHeight(), path);
    update();
}

void BrushStrokeThumbnail::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const int h = height() - kLabelHeight;
    const double dab_scale = std::min<double>(1, static_cast<double>(h) / DabSide());
    const QRectF dab_rect(0, 0, DabSide() * dab_scale, DabSide() * dab_scale);
    const double strip_w = std::max<double>(0, width() - dab_rect.width() - kGap);
    const double strip_scale = std::min(strip_w / StripWidth(), static_cast<double>(h) / StripHeight());
    const QRectF strip_rect(dab_rect.right() + kGap, 0, StripWidth() * strip_scale, StripHeight() * strip_scale);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(dab_rect, dab_);
    p.drawImage(strip_rect, strip_);
    p.setPen(kFrame);
    p.drawRect(dab_rect);
    p.drawRect(strip_rect);
    p.setPen(LiveTheme::Tone(kText));
    const QString note = !caption_.isEmpty() ? caption_ : (shown_size_ < params_.size)
        ? tr("Tamanho real %1 px (miniatura em %2 px)").arg(params_.size, 0, 'f', 0).arg(shown_size_, 0, 'f', 0)
        : tr("Tamanho %1 px").arg(params_.size, 0, 'f', 0);
    p.drawText(QRectF(0, h, width(), kLabelHeight), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(note, Qt::ElideRight, width()));
}

} // namespace Draw
