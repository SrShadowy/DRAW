// CanvasRenderHandler: o quadro do canvas quando ele é uma superfície da placa (F64b,
// canvas_gpu_surface.hpp). O conteúdo vai direto para a textura da janela; as sobreposições continuam
// com o QPainter, na filha de cima.
#include "canvas_gpu_surface.hpp"
#include "canvas_gpu_view.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_widget.hpp"
#include "../gpu/gpu_dab_accelerator.hpp"

#include <QPainter>
#include <QTimer>

namespace Draw {

bool CanvasRenderHandler::PaintOnSurface(CanvasWidget& w, QPainter& painter, const QRect& repaint_rect) {
    CanvasGpuSurface& surface = *w.gpu_surface_;
    const QSize logical_size = w.size();
    const double dpr = w.devicePixelRatioF();
    const std::optional<Gpu::SurfaceTarget> target = surface.Target();
    const bool had_content = surface.HasContent();
    const bool in_stroke = w.brush_engine_.IsInStroke();
    // Durante o traço muda só o trecho pedido. Fora dele, ou nada mudou desde o último quadro (o anel
    // do cursor andou) ou a vista inteira é desenhada de novo: na placa isso não pesa.
    const bool up_to_date = had_content && (in_stroke || w.viewport_cache_.Matches(w.view_state_, logical_size,
                                                                                   w.canvas_->Width(), w.canvas_->Height(),
                                                                                   w.canvas_->PaperColor()));
    const QRect region = !up_to_date ? QRect(QPoint(0, 0), logical_size) : in_stroke ? repaint_rect : QRect();
    if (!target || !CanvasGpuView::PaintSurface(*target, w.tile_cache_, *w.canvas_, w.view_state_, logical_size, dpr,
                                                region)) {
        surface.SetHasContent(false);
        return false;
    }
    if (in_stroke) {
        if (GpuDabAccelerator* accelerator = CanvasStrokeHandler::ResidentAccelerator(w)) {
            accelerator->PaintResidentOnSurface(*target, *w.canvas_, w.view_state_, logical_size, dpr, region);
        }
        w.viewport_cache_.Invalidate();   // ao soltar, a vista inteira sai dos ladrilhos em dia
    } else if (!up_to_date) {
        w.viewport_cache_.MarkBuiltElsewhere(w.view_state_, logical_size, w.canvas_->Width(), w.canvas_->Height(),
                                             w.canvas_->PaperColor());
    }
    surface.SetHasContent(true);
    if (!had_content && repaint_rect != w.rect()) {
        // A filha de cima podia estar cobrindo a superfície com um quadro do processador.
        QTimer::singleShot(0, &w, [&w] { w.update(); });
    }

    painter.save();
    painter.setTransform(CanvasGpuView::SheetToWindow(w.view_state_, *w.canvas_, logical_size, dpr), true);
    CanvasOverlayRenderer::DrawPaperOutline(painter, *w.canvas_);
    painter.restore();
    return true;
}

} // namespace Draw
