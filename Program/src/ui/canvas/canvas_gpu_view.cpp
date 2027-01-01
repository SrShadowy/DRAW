#include "canvas_gpu_view.hpp"
#include "canvas_gpu_state.hpp"
#include "canvas_overlay_renderer.hpp"
#include "../gpu/gpu_status.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"

#include <QPainter>
#include <QTransform>
#include <cmath>

namespace Draw {

namespace {

constexpr double kExactZoom = 1;   // 100%: um pixel da folha por pixel da janela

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
    const QRect physical = CanvasGpuView::PhysicalRect(wanted, dpr, physical_size);
    QImage region(physical.size(), QImage::Format_ARGB32_Premultiplied);
    const QTransform sheet_to_window = CanvasGpuView::SheetToWindow(view, canvas, logical_size);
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

// Por que esta vista fica no processador mesmo com a opção ligada, ou nullptr se a placa entra.
// Os números que justificam cada regra estão em canvas_gpu_view.hpp.
const char* WhyNotGpu(const ViewState& view, const Canvas& canvas) noexcept {
    if (const char* why = CanvasGpuView::WhyDocumentNotGpu(view, canvas)) {
        return why;
    }
    const bool rotated = std::abs(view.rotation_rad) > CanvasOverlayRenderer::kRotationEpsilon;
    const bool zoomed_out = view.zoom < kExactZoom - CanvasOverlayRenderer::kExactZoomEpsilon;
    return (rotated || zoomed_out) ? nullptr : DRAW_UI_TEXT("Draw::UiText", "zoom de 100% ou mais, sem giro");
}

// A vista fica no processador por `why` (nullptr = a placa entra)? Registra o motivo. Quando a placa é tentada e recusa, quem registra
// é a parte de OpenGL (canvas_gpu_state.cpp), que sabe qual limite estourou.
bool StaysOnCpu(const char* why) {
    if (!CanvasGpuView::IsEnabled()) {
        Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, UiText::tr("desligada"));
        return true;
    }
    if (why != nullptr) {
        Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, UiText::tr(why));
    }
    return why != nullptr;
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

QTransform CanvasGpuView::SheetToWindow(const ViewState& view, const Canvas& canvas, QSize logical_size,
                                        double device_pixel_ratio) {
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
    // Vista só deslocada numa tela sem escala: o caminho de sempre arredonda o deslocamento para
    // pixel inteiro (SnapTranslationToWholePixels); quem pinta por cima dele tem de cair no mesmo lugar.
    if (device_pixel_ratio == kExactZoom && transform.type() == QTransform::TxTranslate) {
        return QTransform::fromTranslate(std::round(transform.dx()), std::round(transform.dy()));
    }
    return transform;
}

const char* CanvasGpuView::WhyDocumentNotGpu(const ViewState& view, const Canvas& canvas) noexcept {
    if (view.grayscale_view) {
        return DRAW_UI_TEXT("Draw::UiText", "vista em preto e branco");
    }
    if (view.tones_view) {
        return DRAW_UI_TEXT("Draw::UiText", "vista em poucos tons");
    }
    if (canvas.PaperColor().a != Gpu::kOpaqueAlpha) {
        return DRAW_UI_TEXT("Draw::UiText", "papel transparente");
    }
    return nullptr;
}

bool CanvasGpuView::WantsGpu(const ViewState& view, const Canvas& canvas) noexcept {
    return IsEnabled() && WhyNotGpu(view, canvas) == nullptr;
}

bool CanvasGpuView::RenderWithGpu(QImage& image, const TileCache& tiles, const Canvas& canvas,
                                  const ViewState& view, QSize logical_size) {
    const QTransform sheet_to_window = CanvasGpuView::SheetToWindow(view, canvas, logical_size);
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

QRect CanvasGpuView::PhysicalRect(const QRect& logical, double device_pixel_ratio, QSize physical_size) {
    const QTransform to_physical = QTransform::fromScale(device_pixel_ratio, device_pixel_ratio);
    return to_physical.mapRect(QRectF(logical)).toAlignedRect().intersected(QRect(QPoint(0, 0), physical_size));
}

bool CanvasGpuView::PaintSurface(const Gpu::SurfaceTarget& surface, const TileCache& tiles, const Canvas& canvas,
                                 const ViewState& view, QSize logical_size, double device_pixel_ratio,
                                 const QRect& screen_rect) {
    if (StaysOnCpu(WhyDocumentNotGpu(view, canvas))) {
        return false;
    }
    const QRect physical = PhysicalRect(screen_rect, device_pixel_ratio, surface.size);
    if (!physical.isEmpty() &&
        !RenderViewOnSurface(surface, physical, tiles, canvas, view, logical_size,
                             SheetToWindow(view, canvas, logical_size, device_pixel_ratio))) {
        return false;
    }
    Gpu::Settings::SetViewStatus(Gpu::Backend::OpenGl, UiText::tr("ativa, direto na janela"));
    return true;
}

void CanvasGpuView::BuildViewportImage(QImage& image, const TileCache& tiles, const Canvas& canvas,
                                       const ViewState& view, QSize logical_size) {
    if (StaysOnCpu(WhyNotGpu(view, canvas)) || !RenderWithGpu(image, tiles, canvas, view, logical_size)) {
        PaintWithPainter(image, tiles, canvas, view, logical_size);
        return;
    }
    Gpu::Settings::SetViewStatus(Gpu::Backend::OpenGl, UiText::tr("ativa"));
}

void CanvasGpuView::PaintContent(QPainter& painter, const TileCache& tiles, const Canvas& canvas,
                                 const ViewState& view, QSize logical_size, const QRect& screen_rect) {
    if (StaysOnCpu(WhyNotGpu(view, canvas)) || !PaintRegionWithGpu(painter, tiles, canvas, view, logical_size, screen_rect)) {
        CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(logical_size), screen_rect);
        return;
    }
    Gpu::Settings::SetViewStatus(Gpu::Backend::OpenGl, UiText::tr("ativa"));
}

} // namespace Draw
