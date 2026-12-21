#include "canvas_gpu_view.hpp"
#include "canvas_gpu_state.hpp"
#include "canvas_overlay_renderer.hpp"
#include "../gpu/gpu_status.hpp"
#include "../../core/canvas/canvas.hpp"

#include <QPainter>
#include <QTransform>
#include <cmath>

namespace Draw {

namespace {

constexpr uint8_t kOpaqueAlpha = 255;
constexpr double kExactZoom = 1;   // 100%: um pixel da folha por pixel da janela

// A mesma transformação de PaintCanvasContent, de pixels da folha para pixels lógicos da janela
// (sem o arredondamento da translação, que só importa em 100% sem giro, onde a placa não entra).
QTransform SheetToWindow(const ViewState& view, const Canvas& canvas, QSize logical_size) {
    QTransform transform;
    const QPointF window_center = QRectF(QPointF(0, 0), QSizeF(logical_size)).center();
    const QPointF sheet_center = QRectF(0, 0, canvas.Width(), canvas.Height()).center();
    transform.translate(window_center.x() + view.pan.x, window_center.y() + view.pan.y);
    transform.rotateRadians(view.rotation_rad);
    transform.scale(view.zoom, view.zoom);
    if (view.flip_horizontal) {
        transform.scale(-1, 1);
    }
    transform.translate(-sheet_center.x(), -sheet_center.y());
    return transform;
}

// Trecho `screen_rect` da vista pela placa, pintado em `painter` (o widget, sem transformação). A
// placa desenha a vista inteira e só o trecho volta para a memória; o contorno da folha entra por
// cima, com a mesma transformação deslocada para o canto do trecho.
bool PaintRegionWithGpu(QPainter& painter, const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                        const ViewState& view, QSize logical_size, const QRect& screen_rect) {
    const QRect whole(QPoint(0, 0), logical_size);
    const QRect wanted = (screen_rect.isValid() && !screen_rect.isEmpty()) ? screen_rect.intersected(whole) : whole;
    if (wanted.isEmpty()) {
        return true;
    }
    const qreal dpr = painter.device()->devicePixelRatioF();
    const QSize physical_size = (QSizeF(logical_size) * dpr).toSize();
    const QRect physical = QRectF(wanted.x() * dpr, wanted.y() * dpr, wanted.width() * dpr, wanted.height() * dpr)
                               .toAlignedRect()
                               .intersected(QRect(QPoint(0, 0), physical_size));
    QImage region(physical.size(), QImage::Format_ARGB32_Premultiplied);
    const QTransform sheet_to_window = SheetToWindow(view, canvas, logical_size);
    if (!RenderViewWithGpu(region, physical_size, physical.topLeft(), tiles, canvas, view, logical_size,
                           sheet_to_window)) {
        return false;
    }
    QPainter outline(&region);
    outline.setRenderHint(QPainter::Antialiasing, true);
    outline.setTransform(sheet_to_window * QTransform::fromScale(dpr, dpr) *
                         QTransform::fromTranslate(-physical.x(), -physical.y()));
    CanvasOverlayRenderer::DrawPaperOutline(outline, canvas);
    outline.end();
    region.setDevicePixelRatio(dpr);
    painter.drawImage(QPointF(physical.topLeft()) / dpr, region);
    return true;
}

void PaintWithPainter(QImage& image, const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                      const ViewState& view, QSize logical_size) {
    QPainter painter(&image);
    CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(logical_size),
                                              QRect(QPoint(0, 0), logical_size));
}


} // namespace

void CanvasGpuView::SetEnabled(bool enabled) noexcept { Gpu::Settings::SetViewEnabled(enabled); }

bool CanvasGpuView::IsEnabled() noexcept { return Gpu::Settings::ViewEnabled(); }

bool CanvasGpuView::WantsGpu(const ViewState& view, const Canvas& canvas) noexcept {
    if (!IsEnabled() || view.grayscale_view || canvas.PaperColor().a != kOpaqueAlpha) {
        return false;
    }
    const bool rotated = std::abs(view.rotation_rad) > CanvasOverlayRenderer::kRotationEpsilon;
    const bool zoomed_out = view.zoom < kExactZoom - CanvasOverlayRenderer::kExactZoomEpsilon;
    return rotated || zoomed_out;
}

bool CanvasGpuView::RenderWithGpu(QImage& image, const TileCache& tiles, const Canvas& canvas,
                                  const ViewState& view, QSize logical_size) {
    const QTransform sheet_to_window = SheetToWindow(view, canvas, logical_size);
    if (!RenderViewWithGpu(image, image.size(), QPoint(0, 0), tiles, canvas, view, logical_size, sheet_to_window)) {
        return false;
    }
    // O contorno da folha fica com o QPainter, igual ao do caminho de sempre.
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setTransform(sheet_to_window);
    CanvasOverlayRenderer::DrawPaperOutline(painter, canvas);
    return true;
}

void CanvasGpuView::BuildViewportImage(QImage& image, const TileCache& tiles, const Canvas& canvas,
                                       const ViewState& view, QSize logical_size) {
    if (!IsEnabled()) {
        Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("desligada"));
    } else if (!WantsGpu(view, canvas)) {
        Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("vista não elegível"));
    } else if (RenderWithGpu(image, tiles, canvas, view, logical_size)) {
        Gpu::Settings::SetViewStatus(Gpu::Backend::OpenGl, QStringLiteral("ativo"));
        return;
    } else {
        Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("OpenGL indisponível ou vista recusada"));
    }
    PaintWithPainter(image, tiles, canvas, view, logical_size);
}

void CanvasGpuView::PaintContent(QPainter& painter, const TileCache& tiles, const Canvas& canvas,
                                 const ViewState& view, QSize logical_size, const QRect& screen_rect) {
    if (!WantsGpu(view, canvas)) {
        if (!IsEnabled()) {
            Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("desligada"));
        } else {
            Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("vista não elegível"));
        }
        CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(logical_size), screen_rect);
    } else if (!PaintRegionWithGpu(painter, tiles, canvas, view, logical_size, screen_rect)) {
        Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, QStringLiteral("OpenGL indisponível ou vista recusada"));
        CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(logical_size), screen_rect);
    } else {
        Gpu::Settings::SetViewStatus(Gpu::Backend::OpenGl, QStringLiteral("ativo"));
    }
}

} // namespace Draw
