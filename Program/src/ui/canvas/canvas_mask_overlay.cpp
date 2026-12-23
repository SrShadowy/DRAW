#include "canvas_mask_overlay.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_widget.hpp"
#include <QPainter>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kLevels = 256;
constexpr int kMaxLevel = kLevels - 1;
// Vermelho da máscara: forte o bastante para ver, fraco o bastante para não tapar o desenho.
constexpr int kTintRed = 235;
constexpr int kTintGreen = 45;
constexpr int kTintBlue = 60;
constexpr int kTintMaxAlpha = 130;

// Cor na tela de cada valor da máscara (0 = mostra tudo, 255 = esconde tudo).
QList<QRgb> BuildColors(MaskView view) {
    QList<QRgb> colors(kLevels);
    for (int hide = 0; hide < kLevels; ++hide) {
        const int light = kMaxLevel - hide;
        colors[hide] = view == MaskView::OnlyMask
                           ? qRgb(light, light, light)
                           : qRgba(kTintRed, kTintGreen, kTintBlue, hide * kTintMaxAlpha / kMaxLevel);
    }
    return colors;
}

const QList<QRgb>& Colors(MaskView view) {
    static const QList<QRgb> tint = BuildColors(MaskView::Tint);
    static const QList<QRgb> gray = BuildColors(MaskView::OnlyMask);
    return view == MaskView::OnlyMask ? gray : tint;
}

void CopyLevels(const Tile& tile, QImage& image) {
    const Color32* from = tile.Data();
    for (int y = 0; y < Tile::SIZE; ++y) {
        uchar* line = image.scanLine(y);
        for (int x = 0; x < Tile::SIZE; ++x) {
            line[x] = from[x].a;
        }
        from += Tile::SIZE;
    }
}

struct TileRange {
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;

    [[nodiscard]] bool Contains(uint64_t key) const noexcept {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        return tx >= tx_min && tx <= tx_max && ty >= ty_min && ty <= ty_max;
    }
};

const Layer* ShownLayer(const Canvas* canvas) {
    const Layer* layer = canvas ? canvas->ActiveLayer() : nullptr;
    return (layer && layer->PaintsOnMask() && layer->IsVisible()) ? layer : nullptr;
}

// Imagem do ladrilho, refeita só se ele mudou desde o último quadro.
const QImage& TileImage(MaskViewState& state, uint64_t key, const TilePtr& tile) {
    MaskViewState::CachedTile& cached = state.tiles[key];
    if (cached.image.isNull()) {
        cached.image = QImage(Tile::SIZE, Tile::SIZE, QImage::Format_Indexed8);
    } else if (cached.revision == tile->Revision() && cached.source.lock() == tile) {
        return cached.image;
    }
    CopyLevels(*tile, cached.image);
    cached.source = tile;
    cached.revision = tile->Revision();
    return cached.image;
}

} // namespace

bool CanvasMaskOverlay::IsOn(const CanvasWidget& widget, MaskView view) noexcept {
    return view == MaskView::OnlyMask ? widget.mask_view_.only_mask_on : widget.mask_view_.tint_on;
}

void CanvasMaskOverlay::SetOn(CanvasWidget& widget, MaskView view, bool on) {
    bool& state = view == MaskView::OnlyMask ? widget.mask_view_.only_mask_on : widget.mask_view_.tint_on;
    if (state != on) {
        state = on;
        widget.update();
    }
}

void CanvasMaskOverlay::OnTargetChanged(CanvasWidget& widget) {
    const MaskViewState& state = widget.mask_view_;
    const Layer* layer = ShownLayer(widget.canvas_.get());
    const bool shows = layer && (state.tint_on || state.only_mask_on);
    if (shows != state.was_shown || (shows && layer->Id() != state.layer_id)) {
        widget.update();
    }
}

void CanvasMaskOverlay::Draw(QPainter& painter, CanvasWidget& widget) {
    MaskViewState& state = widget.mask_view_;
    const Layer* layer = ShownLayer(widget.canvas_.get());
    state.was_shown = layer && (state.tint_on || state.only_mask_on);
    if (!state.was_shown) {
        state.tiles.clear();
        return;
    }
    if (state.layer_id != layer->Id()) {
        state.tiles.clear();
        state.layer_id = layer->Id();
    }

    const Canvas& canvas = *widget.canvas_;
    TileRange range;
    CanvasOverlayRenderer::GetVisibleTileBounds(widget.view_state_, widget.size(), canvas.Width(), canvas.Height(),
                                                range.tx_min, range.tx_max, range.ty_min, range.ty_max);
    std::erase_if(state.tiles, [&](const auto& entry) {
        return !range.Contains(entry.first) || !layer->MaskGrid().Tiles().contains(entry.first);
    });

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, CanvasOverlayRenderer::NeedsSmoothFilter(widget.view_state_));
    const MaskView view = state.only_mask_on ? MaskView::OnlyMask : MaskView::Tint;
    if (view == MaskView::OnlyMask) {
        painter.fillRect(QRect(0, 0, canvas.Width(), canvas.Height()), Qt::white);
    }
    const QRectF clip = painter.clipBoundingRect();
    for (const auto& [key, tile] : layer->MaskGrid().Tiles()) {
        const int32_t left = SparseGrid::KeyToTileX(key) * Tile::SIZE;
        const int32_t top = SparseGrid::KeyToTileY(key) * Tile::SIZE;
        const QRect piece(0, 0, std::min(Tile::SIZE, canvas.Width() - left), std::min(Tile::SIZE, canvas.Height() - top));
        const QRect target = piece.translated(left, top);
        if (!tile || !range.Contains(key) || (!clip.isEmpty() && !clip.intersects(QRectF(target)))) {
            continue;
        }
        TileImage(state, key, tile);
        QImage& image = state.tiles[key].image;
        if (image.colorTable() != Colors(view)) {
            image.setColorTable(Colors(view));
        }
        painter.drawImage(target, image, piece);
    }
    painter.restore();
}

} // namespace Draw
