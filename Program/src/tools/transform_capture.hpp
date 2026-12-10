#pragma once

#include "../core/canvas.hpp"
#include "../core/types.hpp"
#include <QImage>
#include <unordered_map>

namespace Draw {

// Determina o retângulo fonte para início da transformação:
// seleção ativa (quando solicitada), conteúdo da camada ou 50% central.
RectI ResolveTransformSourceRect(const Canvas& canvas, Layer& layer, bool respect_selection);

// Salva cópias dos ladrilhos interceptados por `rect` para restauração/undo.
// Quando `only_missing` é true, preserva snapshots já existentes no mapa.
void SnapshotTileRegion(const Layer* layer,
                        const RectI& rect,
                        std::unordered_map<uint64_t, TilePtr>& orig_tiles,
                        bool only_missing);

// Captura pixels não transparentes de `src_rect` para QImage e limpa a origem.
// Itera por ladrilho para evitar consultas GetPixel/SetPixel no loop de pixel.
QImage CaptureAndClearLayerRegion(Layer& layer,
                                  const RectI& src_rect,
                                  const Selection* selection);

// Grava pixels com alfa > 0 da imagem na camada alvo a partir de (dst_x0, dst_y0).
void BlitImageToLayer(Layer& layer, const QImage& img, int32_t dst_x0, int32_t dst_y0);

} // namespace Draw
