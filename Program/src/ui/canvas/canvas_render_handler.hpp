#pragma once

#include "../../core/base/types.hpp"
#include <QRect>
#include <utility>
#include <vector>

class QPainter;
class QPaintEvent;

namespace Draw {

class CanvasWidget;

// Desenho do quadro do CanvasWidget: conteúdo do documento (fundo + papel +
// ladrilhos), gestão do cache de ladrilhos compostos e sobreposições transitórias.
//
// Vive fora de canvas_widget.cpp porque o cache de viewport e a política de
// repintura formam um assunto próprio (regras/03 §2) e porque o widget já
// carregava interação, navegação e transação no mesmo arquivo.
class CanvasRenderHandler {
public:
    // Pinta o quadro pedido pelo paintEvent, do jeito que o backing store exige.
    static void Paint(CanvasWidget& widget, QPaintEvent* event);

    static void FlushPendingDirtyTiles(CanvasWidget& widget);
    static void UpdateOffscreenVisibleTiles(CanvasWidget& widget);
    // `dirty_rects` (opcional, mesmo índice): recompõe só esse trecho de cada ladrilho.
    static void UpdateCompositeTiles(CanvasWidget& widget,
                                     const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles,
                                     const std::vector<RectI>* dirty_rects = nullptr);
    static void UpdateCompositeRect(CanvasWidget& widget, const RectI& dirty_rect);
    static void RecompositeAll(CanvasWidget& widget);
    static void RecompositeAppearance(CanvasWidget& widget);

private:
    // Mantém o cache coerente e devolve true quando ele foi reconstruído por
    // inteiro (a tela precisa ser repintada toda).
    static bool EnsureViewportCache(CanvasWidget& widget);
    static void PaintContent(CanvasWidget& widget, QPainter& painter, const QRect& screen_rect);
    static void DrawOverlays(CanvasWidget& widget, QPainter& painter);
};

} // namespace Draw
