// CanvasOverlayRenderer: vista espelhada ou girada em 90°, 180° ou 270°. Pelo caminho geral o Qt
// reamostra ladrilho por ladrilho: custa várias vezes a vista reta e borra a 100%. Aqui o trecho é
// montado em pé, pelo caminho reto, e virado por cópia exata de pixels.
#include "canvas_overlay_renderer.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace Draw {

namespace {

constexpr int kQuarterTurns = 4;
// Altura das faixas: o trecho temporário cabe no cache do processador.
constexpr int kBandHeightPx = 128;

// Quantos quartos de volta a vista tem, se for um ângulo reto.
std::optional<int> QuarterTurnsOf(double rotation_rad) {
    const double turns = rotation_rad / (std::numbers::pi / 2.0);
    const double whole = std::round(turns);
    if (std::abs(turns - whole) > CanvasOverlayRenderer::kRotationEpsilon) {
        return std::nullopt;
    }
    return (static_cast<int>(whole) % kQuarterTurns + kQuarterTurns) % kQuarterTurns;
}

// Desfaz o giro e depois o espelho de um deslocamento medido a partir do centro da tela.
QPointF Upright(QPointF offset, int turns, bool flipped) {
    for (int i = 0; i < turns; ++i) {
        offset = QPointF(offset.y(), -offset.x());
    }
    return flipped ? QPointF(-offset.x(), offset.y()) : offset;
}

QImage Mirrored(QImage image, bool horizontally, bool vertically) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    Qt::Orientations axes;
    axes.setFlag(Qt::Horizontal, horizontally);
    axes.setFlag(Qt::Vertical, vertically);
    return std::move(image).flipped(axes);
#else
    return std::move(image).mirrored(horizontally, vertically);
#endif
}

// Espelha e depois gira, como a vista.
QImage Reorient(QImage image, int turns, bool flipped) {
    const bool half_turn = turns >= 2;
    if (flipped || half_turn) {
        image = Mirrored(std::move(image), flipped != half_turn, half_turn);
    }
    return turns % 2 == 0 ? image : image.transformed(QTransform(0, 1, -1, 0, 0, 0));
}

} // namespace

bool CanvasOverlayRenderer::PaintRightAngleView(QPainter& painter,
                                                const std::unordered_map<uint64_t, QImage>& tile_cache,
                                                const Canvas& canvas, const ViewState& view_state,
                                                QSizeF viewport_size, const QRect& target) {
    const std::optional<int> turns = QuarterTurnsOf(view_state.rotation_rad);
    const bool flipped = view_state.flip_horizontal;
    if (!turns || (*turns == 0 && !flipped)) {
        return false;
    }
    // Com escala de tela quebrada (125%, 150%) o trecho não começa em pixel inteiro.
    const double dpr = painter.device()->devicePixelRatioF();
    if (dpr != std::round(dpr)) {
        return false;
    }

    ViewState upright = view_state;
    const QPointF pan = Upright(QPointF(view_state.pan.x, view_state.pan.y), *turns, flipped);
    upright.pan = Vec2(pan.x(), pan.y());
    upright.rotation_rad = 0.0;
    upright.flip_horizontal = false;
    const QSizeF upright_size = *turns % 2 == 0 ? viewport_size : viewport_size.transposed();
    const QPointF center(viewport_size.width() / 2.0, viewport_size.height() / 2.0);
    const QPointF upright_center(upright_size.width() / 2.0, upright_size.height() / 2.0);

    for (int top = target.top(); top <= target.bottom(); top += kBandHeightPx) {
        const QRect band(target.left(), top, target.width(), std::min(kBandHeightPx, target.bottom() + 1 - top));
        const QRectF band_f(band);
        const QRect source = QRectF(Upright(band_f.topLeft() - center, *turns, flipped) + upright_center,
                                    Upright(band_f.bottomRight() - center, *turns, flipped) + upright_center)
                                 .normalized()
                                 .toRect();
        QImage image(source.size() * static_cast<int>(dpr), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        QPainter band_painter(&image);
        // Pela janela do painter, e não por translate(): o caminho reto arredonda o deslocamento da
        // folha, e com a origem da faixa na conta cada faixa arredondaria para um lado.
        band_painter.setWindow(source);
        band_painter.setViewport(QRect(QPoint(0, 0), source.size()));
        PaintCanvasContent(band_painter, tile_cache, canvas, upright, upright_size, source);
        band_painter.end();
        painter.drawImage(band.topLeft(), Reorient(std::move(image), *turns, flipped));
    }
    return true;
}

} // namespace Draw
