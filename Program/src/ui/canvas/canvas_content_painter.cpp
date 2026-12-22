// CanvasOverlayRenderer: papel da folha e costura das emendas entre ladrilhos na vista girada.
// Separado de canvas_overlay_renderer.cpp (teto G5).
#include "canvas_overlay_renderer.hpp"
#include "canvas_display_filter.hpp"
#include "../../core/tiles/tile.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Faixa de canvas que a costura redesenha, para cada lado de uma emenda. O pixel sem dono fica a
// uma fração de pixel da emenda, então dois pixels de canvas sobram em qualquer zoom.
constexpr int32_t kSeamHalfWidthPx = 2;
// A costura não chega ao contorno da folha, que DrawPaper desenha sobre a borda.
constexpr int32_t kPaperOutlineInsetPx = 1;
// Folga, em pixels de canvas, em volta do trecho de tela convertido para o canvas.
constexpr int32_t kAreaMarginPx = 1;

// Parte do canvas (em pixels do canvas) que aparece em `screen_rect`, sem o contorno da folha.
QRect CanvasAreaOnScreen(const ViewState& view_state, QSizeF viewport_size, const Canvas& canvas,
                         const QRect& screen_rect) {
    const QRectF target(screen_rect);
    const Vec2 center(viewport_size.width() / 2, viewport_size.height() / 2);
    const Vec2 corners[] = {
        view_state.ScreenToCanvas(Vec2(target.left(), target.top()), center, canvas.Width(), canvas.Height()),
        view_state.ScreenToCanvas(Vec2(target.right(), target.top()), center, canvas.Width(), canvas.Height()),
        view_state.ScreenToCanvas(Vec2(target.left(), target.bottom()), center, canvas.Width(), canvas.Height()),
        view_state.ScreenToCanvas(Vec2(target.right(), target.bottom()), center, canvas.Width(), canvas.Height())};
    double min_x = corners[0].x;
    double max_x = corners[0].x;
    double min_y = corners[0].y;
    double max_y = corners[0].y;
    for (const Vec2& corner : corners) {
        min_x = std::min(min_x, corner.x);
        max_x = std::max(max_x, corner.x);
        min_y = std::min(min_y, corner.y);
        max_y = std::max(max_y, corner.y);
    }
    const QRect visible(QPoint(static_cast<int>(std::floor(min_x)) - kAreaMarginPx,
                               static_cast<int>(std::floor(min_y)) - kAreaMarginPx),
                        QPoint(static_cast<int>(std::ceil(max_x)) + kAreaMarginPx,
                               static_cast<int>(std::ceil(max_y)) + kAreaMarginPx));
    const QRect sheet(kPaperOutlineInsetPx, kPaperOutlineInsetPx,
                      canvas.Width() - 2 * kPaperOutlineInsetPx, canvas.Height() - 2 * kPaperOutlineInsetPx);
    return visible.intersected(sheet);
}

// Um trecho do canvas já composto sobre o papel: opaco, pode cobrir o que estiver na tela.
QImage ComposeOverPaper(const std::unordered_map<uint64_t, QImage>& tile_cache, const Canvas& canvas,
                        const QRect& region, bool grayscale) {
    QImage image(region.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(CanvasOverlayRenderer::WorkspaceColor());
    QPainter painter(&image);
    painter.translate(-region.x(), -region.y());
    CanvasOverlayRenderer::FillPaper(painter, canvas);
    CanvasOverlayRenderer::DrawTiledCanvas(painter, tile_cache,
                                           region.left() / Tile::SIZE, region.right() / Tile::SIZE,
                                           region.top() / Tile::SIZE, region.bottom() / Tile::SIZE, false);
    painter.end();
    return grayscale ? DesaturateImage(image) : image;
}

// Primeira emenda (múltiplo do ladrilho, fora da borda do canvas) em `position` ou depois dela.
int32_t FirstSeamAtOrAfter(int32_t position) noexcept {
    const int32_t index = (std::max(position, 1) + Tile::SIZE - 1) / Tile::SIZE;
    return index * Tile::SIZE;
}

} // namespace

void CanvasOverlayRenderer::FillPaper(QPainter& painter, const Canvas& canvas, bool grayscale) {
    QRect canvas_rect(0, 0, canvas.Width(), canvas.Height());
    Color32 pc = canvas.PaperColor();
    if (grayscale) {
        pc = DesaturateColor(pc);
    }
    if (pc.a == 0) {
        static QPixmap checker;
        if (checker.isNull()) {
            checker = QPixmap(16, 16);
            QPainter cp(&checker);
            cp.fillRect(0, 0, 8, 8, QColor(220, 220, 220));
            cp.fillRect(8, 0, 8, 8, QColor(255, 255, 255));
            cp.fillRect(0, 8, 8, 8, QColor(255, 255, 255));
            cp.fillRect(8, 8, 8, 8, QColor(220, 220, 220));
        }
        painter.fillRect(canvas_rect, QBrush(checker));
    } else {
        painter.fillRect(canvas_rect, QColor(pc.r, pc.g, pc.b, pc.a));
    }
}

void CanvasOverlayRenderer::DrawPaper(QPainter& painter, const Canvas& canvas, bool grayscale) {
    FillPaper(painter, canvas, grayscale);
    DrawPaperOutline(painter, canvas);
}

void CanvasOverlayRenderer::DrawPaperOutline(QPainter& painter, const Canvas& canvas) {
    painter.setPen(QPen(QColor(kPaperOutlineColor), kPaperOutlineWidth));
    painter.drawRect(QRect(0, 0, canvas.Width(), canvas.Height()));
}

void CanvasOverlayRenderer::DrawTileSeams(QPainter& painter, const std::unordered_map<uint64_t, QImage>& tile_cache,
                                          const Canvas& canvas, const ViewState& view_state,
                                          QSizeF viewport_size, const QRect& screen_rect) {
    if (std::abs(view_state.rotation_rad) <= kRotationEpsilon) {
        return;
    }
    const QRect area = CanvasAreaOnScreen(view_state, viewport_size, canvas, screen_rect);
    if (area.isEmpty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, NeedsSmoothFilter(view_state));
    const int32_t strip_width = 2 * kSeamHalfWidthPx;
    // Emendas verticais: uma faixa de cima a baixo da área em cada x múltiplo do ladrilho.
    for (int32_t seam = FirstSeamAtOrAfter(area.left() - kSeamHalfWidthPx);
         seam <= area.right() + kSeamHalfWidthPx && seam < canvas.Width(); seam += Tile::SIZE) {
        const QRect strip = QRect(seam - kSeamHalfWidthPx, area.top(), strip_width, area.height()).intersected(area);
        if (!strip.isEmpty()) {
            painter.drawImage(strip.topLeft(), ComposeOverPaper(tile_cache, canvas, strip, view_state.grayscale_view));
        }
    }
    // Emendas horizontais: uma faixa de lado a lado da área em cada y múltiplo do ladrilho.
    for (int32_t seam = FirstSeamAtOrAfter(area.top() - kSeamHalfWidthPx);
         seam <= area.bottom() + kSeamHalfWidthPx && seam < canvas.Height(); seam += Tile::SIZE) {
        const QRect strip = QRect(area.left(), seam - kSeamHalfWidthPx, area.width(), strip_width).intersected(area);
        if (!strip.isEmpty()) {
            painter.drawImage(strip.topLeft(), ComposeOverPaper(tile_cache, canvas, strip, view_state.grayscale_view));
        }
    }
    painter.restore();
}

} // namespace Draw
