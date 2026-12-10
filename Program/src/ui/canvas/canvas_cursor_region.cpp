#include "canvas_cursor_region.hpp"

#include <QList>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Abaixo deste lado o quadrado é pequeno: repintá-lo inteiro custa menos que recortar o anel
// (o desenho do próprio círculo fica mais lento sob um recorte de vários retângulos).
constexpr int kRingRegionMinSidePx = 512;
// A região só vale a pena quando cobre no máximo 1/N da área do retângulo que junta tudo.
constexpr long long kRingRegionMinGain = 2;
// Altura das faixas. As divisas ficam em múltiplos fixos da tela (não do anel), para o anel da
// posição anterior e o da nova caírem nas mesmas faixas e a união continuar com poucos retângulos.
constexpr int kRingBandPx = 16;
// Teto de faixas por anel: cada retângulo a mais custa na região e na entrega da tela.
constexpr int kRingMaxBands = 12;

// Folga das contas com o círculo: o centro do cursor é fracionário e cada pixel é um quadrado,
// então na diagonal um pixel tocado pelo anel pode ficar até ~2 px além do raio contado em pixels.
constexpr int kPixelGridSlackPx = 2;

int FloorToBand(int y, int band) noexcept {
    const int remainder = y % band;
    return (remainder < 0) ? y - remainder - band : y - remainder;
}

// Maior inteiro cujo quadrado cabe em `squared` (>= 0).
int FloorSqrt(long long squared) noexcept {
    return static_cast<int>(std::floor(std::sqrt(static_cast<double>(squared))));
}

long long RectArea(const QRect& rect) noexcept {
    return static_cast<long long>(rect.width()) * rect.height();
}

long long RegionArea(const QRegion& region) noexcept {
    long long area = 0;
    for (const QRect& rect : region) {
        area += RectArea(rect);
    }
    return area;
}

} // namespace

QRegion CursorRingRegion(const QRect& ring_bounds) {
    if (ring_bounds.width() < kRingRegionMinSidePx) {
        return QRegion(ring_bounds);
    }
    const QPoint center = ring_bounds.center();
    // O quadrado tem lado 2 × (raio para cima + margem) + 1. O anel pintado fica entre o raio menos
    // a margem e o raio mais a margem; `inner` desconta ainda o arredondamento do raio para cima.
    const int outer = ring_bounds.width() / 2;
    const int inner = outer - 2 * kCursorRingMarginPx - 1;
    const int reach_radius = outer + kPixelGridSlackPx;
    const int hole_radius = inner - kPixelGridSlackPx;
    const long long reach2 = static_cast<long long>(reach_radius) * reach_radius;
    const long long hole2 = static_cast<long long>(hole_radius) * hole_radius;

    QList<QRect> bands;
    const int top = center.y() - outer;
    const int bottom = center.y() + outer;
    // Potência de 2 vezes a faixa mínima: anéis de tamanhos próximos usam a mesma altura.
    int band = kRingBandPx;
    while (band * kRingMaxBands < ring_bounds.height()) {
        band *= 2;
    }
    for (int band_top = FloorToBand(top, band); band_top <= bottom; band_top += band) {
        const int y0 = std::max(band_top, top) - center.y();
        const int y1 = std::min(band_top + band - 1, bottom) - center.y();
        // A linha mais perto do centro dá a maior largura de fora; a mais longe, o menor vão de dentro.
        const int nearest = (y0 <= 0 && y1 >= 0) ? 0 : std::min(std::abs(y0), std::abs(y1));
        const int farthest = std::max(std::abs(y0), std::abs(y1));
        const int reach = FloorSqrt(reach2 - static_cast<long long>(nearest) * nearest);
        const int height = y1 - y0 + 1;
        const int hole = (farthest < hole_radius)
            ? FloorSqrt(hole2 - static_cast<long long>(farthest) * farthest)
            : 0;
        if (hole > 1) {
            // Em |x| < hole todas as linhas da faixa estão dentro do círculo interno: nada do anel.
            bands.append(QRect(center.x() - reach, center.y() + y0, reach - hole + 1, height));
            bands.append(QRect(center.x() + hole, center.y() + y0, reach - hole + 1, height));
        } else {
            bands.append(QRect(center.x() - reach, center.y() + y0, 2 * reach + 1, height));
        }
    }

    QRegion region;
    region.setRects(bands.constData(), static_cast<int>(bands.size()));
    // O ponto do centro do cursor.
    region += QRect(center.x() - kCursorRingMarginPx, center.y() - kCursorRingMarginPx,
                    2 * kCursorRingMarginPx + 1, 2 * kCursorRingMarginPx + 1);
    return region.intersected(ring_bounds);
}

QRect StrokeRepaintBounds(const QRect& stamped, const QRect& ring_bounds, const QRect& last_ring_bounds) {
    QRect whole = stamped.isEmpty() ? ring_bounds : stamped.united(ring_bounds);
    if (last_ring_bounds.isValid()) {
        whole = whole.united(last_ring_bounds);
    }
    return whole;
}

QRegion StrokeRepaintRegion(const QRect& stamped, const QRect& ring_bounds, const QRect& last_ring_bounds) {
    const QRect whole = StrokeRepaintBounds(stamped, ring_bounds, last_ring_bounds);
    if (ring_bounds.width() < kRingRegionMinSidePx) {
        return QRegion(whole);
    }

    QRegion region = CursorRingRegion(ring_bounds);
    if (!stamped.isEmpty()) {
        region += stamped;
    }
    if (last_ring_bounds.isValid()) {
        region += CursorRingRegion(last_ring_bounds);
    }
    if (RegionArea(region) * kRingRegionMinGain > RectArea(whole)) {
        return QRegion(whole);
    }
    return region;
}

} // namespace Draw
