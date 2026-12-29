#pragma once

#include "../../core/base/types.hpp"
#include <QRect>
#include <cstddef>
#include <map>
#include <utility>
#include <vector>

class QPainter;
class QPaintEvent;
class QWidget;

namespace Draw {

class CanvasWidget;
class GpuDabAccelerator;

// Desenho do quadro do CanvasWidget: conteúdo do documento (fundo + papel +
// ladrilhos), gestão do cache de ladrilhos compostos e sobreposições transitórias.
//
// Vive fora de canvas_widget.cpp porque o cache de viewport e a política de
// repintura formam um assunto próprio (regras/03 §2) e porque o widget já
// carregava interação, navegação e transação no mesmo arquivo.
class CanvasRenderHandler {
public:
    // Pinta em `device` o quadro pedido pelo paintEvent, do jeito que o backing store exige. `device` é o
    // próprio canvas ou, com ele como superfície da placa, a filha que o cobre (canvas_gpu_surface.hpp).
    static void Paint(CanvasWidget& widget, QPaintEvent* event, QWidget& device);

    static void FlushPendingDirtyTiles(CanvasWidget& widget);
    // Camada residente, depois do último carimbo: recompõe até `limit` ladrilhos cujos pixels já
    // voltaram, em vez de todos juntos quando o traço fecha. Com contorno de pasta (o vizinho também
    // muda) não faz nada: fica para o fechamento. Devolve quantos recompôs.
    static size_t RecomposeLanded(CanvasWidget& widget, const GpuDabAccelerator& accelerator, size_t limit);
    static void UpdateOffscreenVisibleTiles(CanvasWidget& widget);
    // `dirty_rects` (opcional, mesmo índice): recompõe só esse trecho de cada ladrilho.
    static void UpdateCompositeTiles(CanvasWidget& widget,
                                     const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles,
                                     const std::vector<RectI>* dirty_rects = nullptr);
    static void UpdateCompositeRect(CanvasWidget& widget, const RectI& dirty_rect);
    // O mesmo trecho, mas recomposto só na próxima repintura e só onde está à vista: para gestos que
    // mudam a camada várias vezes por quadro. Quem chama pede a repintura (update).
    static void MarkRectDirty(CanvasWidget& widget, const RectI& dirty_rect);
    static void RecompositeAll(CanvasWidget& widget);
    static void RecompositeAppearance(CanvasWidget& widget);

private:
    static void RecomposeEntries(CanvasWidget& widget, const std::map<std::pair<int32_t, int32_t>, RectI>& entries);
    // Mantém o cache coerente e devolve true quando ele foi reconstruído por
    // inteiro (a tela precisa ser repintada toda).
    static bool EnsureViewportCache(CanvasWidget& widget);
    static void PaintContent(CanvasWidget& widget, QPainter& painter, const QRect& screen_rect);
    // F64b: conteúdo na superfície da placa e o contorno da folha em `painter`. false = a vista não pode
    // ser da placa agora: quem chama pinta tudo em `painter`.
    static bool PaintOnSurface(CanvasWidget& widget, QPainter& painter, const QRect& repaint_rect);
    static void DrawOverlays(CanvasWidget& widget, QPainter& painter);
};

} // namespace Draw
