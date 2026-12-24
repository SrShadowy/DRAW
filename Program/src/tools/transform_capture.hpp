#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include <QImage>
#include <unordered_map>
#include <vector>

namespace Draw {

// As imagens capturadas guardam a cor como a camada: NÃO pré-multiplicada. O formato tem de dizer isso,
// ou o Qt mistura a borda com o preto do pixel transparente ao reamostrar e ao pintar a prévia.
inline constexpr QImage::Format kCaptureFormat = QImage::Format_ARGB32;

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

// Devolve à camada os ladrilhos guardados por SnapshotTileRegion, byte a byte (ladrilho que não
// existia volta a não existir).
void RestoreTileSnapshot(Layer& layer, const std::unordered_map<uint64_t, TilePtr>& orig_tiles);

// F39c — retângulo fonte de uma transformação de várias camadas: a seleção ativa, ou a união do
// conteúdo das camadas. Vazio = nenhuma delas tem conteúdo.
RectI ResolveGroupSourceRect(const Canvas& canvas, const std::vector<Layer*>& layers);

// F39c — prévia de uma transformação de várias camadas: as camadas `layer_ids` compostas entre si
// (mesma mistura do canvas, sem papel) dentro de `src_rect`, só nos pixels da seleção, se houver.
// Mesmo formato da imagem de CaptureAndClearLayerRegion. Chamar ANTES de limpar as camadas.
QImage ComposeLayersPreview(const Canvas& canvas,
                            const std::vector<int>& layer_ids,
                            const RectI& src_rect,
                            const Selection* selection);

// Grava pixels com alfa > 0 da imagem na camada alvo a partir de (dst_x0, dst_y0).
void BlitImageToLayer(Layer& layer, const QImage& img, int32_t dst_x0, int32_t dst_y0);

// As mesmas operações sobre uma grade qualquer da camada (pixels, máscara ou umidade).
void SnapshotGridRegion(const SparseGrid* grid,
                        const RectI& rect,
                        std::unordered_map<uint64_t, TilePtr>& orig_tiles,
                        bool only_missing);
QImage CaptureAndClearGridRegion(SparseGrid& grid, const RectI& src_rect, const Selection* selection);
void RestoreGridSnapshot(SparseGrid& grid, const std::unordered_map<uint64_t, TilePtr>& orig_tiles);
void BlitImageToGrid(SparseGrid& grid, const QImage& img, int32_t dst_x0, int32_t dst_y0);

// O que acompanha os pixels numa transformação: a máscara da camada vai junto (mesma matriz) e a
// tinta molhada do trecho seca. Os ladrilhos de antes ficam aqui para cancelar e para o desfazer.
struct TransformPlanes {
    std::unordered_map<uint64_t, TilePtr> orig_mask_tiles;
    std::unordered_map<uint64_t, TilePtr> orig_wet_tiles;
};
// No começo do gesto: guarda e limpa máscara e umidade de `src_rect` (só na seleção, se houver).
// Devolve a imagem da máscara capturada (nula se a camada não tem máscara).
QImage CaptureLayerPlanes(Layer& layer, const RectI& src_rect, const Selection* selection,
                          TransformPlanes& planes);
// `image` sem o que a máscara capturada junto esconde: é o que a prévia do gesto mostra.
[[nodiscard]] QImage HiddenByMask(const QImage& image, const QImage& mask);
// Ao confirmar: grava a máscara já transformada em `destination` (canto em x0, y0).
void PlaceLayerMask(Layer& layer, const QImage& reshaped_mask, const RectI& destination,
                    TransformPlanes& planes);
// Ao cancelar: máscara e umidade voltam ao que eram.
void RestoreLayerPlanes(Layer& layer, const TransformPlanes& planes);

} // namespace Draw
