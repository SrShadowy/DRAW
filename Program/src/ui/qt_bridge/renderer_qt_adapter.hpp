#pragma once

#include "../../core/base/memory_reserve.hpp"
#include "../../render/renderer.hpp"
#include <QImage>
#include <vector>

namespace Draw {

// Adaptador de superfície Qt para o orquestrador puro C++ Renderer (F6)
inline TileSurface MakeTileSurface(QImage& image) noexcept {
    TileSurface surface;
    surface.data = image.bits();
    surface.bytes_per_line = static_cast<int32_t>(image.bytesPerLine());
    surface.width = image.width();
    surface.height = image.height();
    surface.premultiplied = (image.format() == QImage::Format_ARGB32_Premultiplied);
    return surface;
}

inline bool CompositeTile(Renderer& renderer, const Canvas& canvas, int32_t tx, int32_t ty, QImage& out_tile_image) {
    if (out_tile_image.width() != Tile::SIZE || out_tile_image.height() != Tile::SIZE ||
        out_tile_image.format() != QImage::Format_ARGB32_Premultiplied) {
        out_tile_image = QImage(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
    }
    out_tile_image.fill(0);
    TileSurface surface = MakeTileSurface(out_tile_image);
    return renderer.CompositeTile(canvas, tx, ty, surface);
}

inline void CompositeRect(Renderer& renderer, const Canvas& canvas, QImage& target_image, const RectI& dirty_rect) {
    if (dirty_rect.IsEmpty()) {
        return;
    }
    TileSurface surface = MakeTileSurface(target_image);
    renderer.CompositeRect(canvas, surface, dirty_rect);
}

inline void CompositeTiles(Renderer& renderer, const Canvas& canvas, QImage& target_image,
                           const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles) {
    if (dirty_tiles.empty()) {
        return;
    }
    TileSurface surface = MakeTileSurface(target_image);
    renderer.CompositeTiles(canvas, surface, dirty_tiles);
}

// `dirty_rects` (opcional, mesmo índice de `dirty_tiles`): só esse trecho de cada ladrilho é
// recomposto na imagem que já existe. Imagem criada aqui não tem composição anterior e recebe o
// ladrilho inteiro.
inline std::vector<uint8_t> CompositeTilesInto(
    Renderer& renderer,
    const Canvas& canvas,
    const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles,
    const std::vector<QImage*>& target_images,
    const std::vector<RectI>* dirty_rects = nullptr) {
    if (dirty_tiles.empty() || target_images.empty()) {
        return {};
    }

    std::vector<TileSurface> targets;
    std::vector<RectI> target_rects;
    targets.reserve(target_images.size());
    target_rects.reserve(target_images.size());
    for (size_t i = 0; i < target_images.size(); ++i) {
        QImage* img = target_images[i];
        if (!img) {
            continue;
        }
        RectI rect = (dirty_rects != nullptr && i < dirty_rects->size()) ? (*dirty_rects)[i] : RectI();
        if (img->width() != Tile::SIZE || img->height() != Tile::SIZE ||
            img->format() != QImage::Format_ARGB32_Premultiplied) {
            *img = QImage(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
            if (img->isNull() && MemoryReserve::Release()) {   // o Qt não lança: devolve imagem vazia
                *img = QImage(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
            }
            rect = RectI();
        }
        targets.push_back(MakeTileSurface(*img));
        target_rects.push_back(rect);
    }
    return renderer.CompositeTilesInto(canvas, dirty_tiles, targets, &target_rects);
}

} // namespace Draw

