#pragma once

#include <QPixmap>
#include <QLabel>
#include <cstdint>

namespace Draw {

class Canvas;
class Layer;

// Serviço de geração e cache assíncrono de miniaturas de camadas (Invariante I5/ROADMAP F3)
class LayerThumbnailService {
public:
    static void UpdateThumbnail(QLabel* label, const Canvas* canvas, const Layer* layer);
    static void UpdateThumbnailAsync(QLabel* label, const Canvas* canvas, const Layer* layer);
    static void InvalidateCache(int layer_id);
    static void ClearCache();
};

} // namespace Draw
