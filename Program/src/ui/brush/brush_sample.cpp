#include "brush_sample.hpp"

#include "../../brush/brush_engine.hpp"
#include "../../core/canvas/canvas.hpp"
#include "brush_preview_canvas.hpp"
#include <QImage>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Draw {

namespace {

constexpr double kSampleDpi = 72;
constexpr int kPoints = 48;
constexpr double kPointIntervalMs = 8;
constexpr double kSideMarginPx = 5;
constexpr double kMinBrushPx = 1.5;
constexpr double kThickestShare = 0.5;   // da altura: sobra lugar para a onda
constexpr double kMiddle = 0.5;          // da altura: a onda passa pelo meio
constexpr double kWaveShare = 0.16;
constexpr double kLeastPressure = 0.15;
constexpr double kPressureRise = 1.6;    // cheio antes do meio, fino só nas pontas

std::vector<StrokePoint> Wave(const QSize& area, double scale) {
    std::vector<StrokePoint> path;
    path.reserve(kPoints + 1);
    const double margin = kSideMarginPx * scale;
    for (int i = 0; i <= kPoints; ++i) {
        const double t = static_cast<double>(i) / kPoints;
        const double x = margin + t * (area.width() - 2 * margin);
        const double y = area.height() * (kMiddle - kWaveShare * std::sin(t * 2 * std::numbers::pi));
        const double pressure = std::clamp(kPressureRise * std::sin(t * std::numbers::pi), kLeastPressure, 1.0);
        path.emplace_back(Vec2(x, y), pressure, 0, 0, 1 + i * kPointIntervalMs);
    }
    return path;
}

BrushParams ForSample(BrushParams params, int height, double scale) {
    if (params.mode == BrushPaintMode::Eraser || params.mode == BrushPaintMode::Blur ||
        params.mode == BrushPaintMode::Smudge) {
        params.mode = BrushPaintMode::Color;
        params.density = 1;
    }
    params.airbrush = false;   // a amostra não tem tempo parado
    params.size = std::clamp(params.size * scale, kMinBrushPx * scale, height * kThickestShare);
    return params;
}

// Preto sobre branco vira a cor pedida com o tom na transparência.
QImage Tinted(const QImage& drawn, const QColor& ink) {
    const QImage gray = drawn.convertToFormat(QImage::Format_Grayscale8);
    QImage tinted(gray.size(), QImage::Format_ARGB32);
    for (int y = 0; y < gray.height(); ++y) {
        const uchar* from = gray.constScanLine(y);
        auto* to = reinterpret_cast<QRgb*>(tinted.scanLine(y));
        for (int x = 0; x < gray.width(); ++x) {
            to[x] = qRgba(ink.red(), ink.green(), ink.blue(), 255 - from[x]);
        }
    }
    return tinted;
}

void FillWhite(Canvas& canvas) {
    SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int ty = 0; ty * Tile::SIZE < canvas.Height(); ++ty) {
        for (int tx = 0; tx * Tile::SIZE < canvas.Width(); ++tx) {
            Color32* data = grid.GetOrCreateTile(tx, ty)->Data();
            std::fill_n(data, Tile::SIZE * Tile::SIZE, Color32(255, 255, 255, 255));
        }
    }
}

} // namespace

QPixmap BrushSample(const BrushParams& params, const QSize& size, const QColor& ink, qreal pixel_ratio) {
    const QSize area = (QSizeF(size) * pixel_ratio).toSize();
    Canvas canvas(area.width(), area.height(), kSampleDpi);
    FillWhite(canvas);
    BrushEngine engine;
    engine.SetParams(ForSample(params, area.height(), pixel_ratio));
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    const std::vector<StrokePoint> path = Wave(area, pixel_ratio);
    engine.BeginStroke(canvas, path.front());
    for (size_t i = 1; i < path.size(); ++i) {
        engine.UpdateStroke(canvas, path[i]);
    }
    engine.EndStroke(canvas);
    QPixmap sample = QPixmap::fromImage(Tinted(LayerImage(canvas), ink));
    sample.setDevicePixelRatio(pixel_ratio);
    return sample;
}

} // namespace Draw
