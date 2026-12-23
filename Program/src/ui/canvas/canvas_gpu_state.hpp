#pragma once

#include "canvas_gpu_view.hpp"
#include "../gpu/gpu_surface_target.hpp"

class QPoint;
class QRect;
class QTransform;

namespace Draw {

// Parte de OpenGL do CanvasGpuView (contexto, programa, texturas dos ladrilhos e leitura de volta).
// Desenha a vista inteira (`physical_size` pixels: fundo, papel opaco e ladrilhos visíveis) e copia
// para `image` o trecho que começa em `read_origin` e tem o tamanho de `image`; `sheet_to_window`
// leva pixels da folha a pixels lógicos da janela. false = não desenhou (sem OpenGL de mesa recente,
// ladrilho de formato inesperado ou memória de vídeo acima do teto único da placa) e `image` fica
// como estava.
[[nodiscard]] bool RenderViewWithGpu(QImage& image, QSize physical_size, QPoint read_origin,
                                     const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                                     const ViewState& view, QSize logical_size,
                                     const QTransform& sheet_to_window);

// F64b: a mesma vista desenhada direto na superfície da janela, só no trecho `physical` (pixels
// físicos, linha 0 em cima), sem voltar para a memória. false = não desenhou (o motivo fica registrado).
[[nodiscard]] bool RenderViewOnSurface(const Gpu::SurfaceTarget& surface, const QRect& physical,
                                       const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                                       const ViewState& view, QSize logical_size,
                                       const QTransform& sheet_to_window);

} // namespace Draw
