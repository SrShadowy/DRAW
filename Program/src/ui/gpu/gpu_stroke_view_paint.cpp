// GpuStrokeView: o quadro da região riscada, para a memória (PaintOver) ou direto na superfície da
// janela (PaintOnSurface, F64b).
#include "gpu_stroke_view_state.hpp"
#include "gpu_layer_session.hpp"
#include "gpu_status.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../canvas/canvas_gpu_view.hpp"
#include "../canvas/canvas_overlay_renderer.hpp"

#include <QImage>
#include <QPainter>
#include <QTransform>
#include <algorithm>

#if QT_CONFIG(opengl)

namespace Draw {

bool GpuStrokeView::State::EnsureTarget(QSize physical_size) {
    if (target && target_size == physical_size) {
        return true;
    }
    target.Reset();
    target_texture.Reset();
    target_texture.Reset(gl, context->MakeTexture(GL_RGBA8, physical_size.width(), physical_size.height(), GL_BGRA,
                                                  GL_UNSIGNED_BYTE, nullptr, false));
    target.Reset(gl, context->MakeTarget(target_texture.Id()));
    target_size = target ? physical_size : QSize();
    return static_cast<bool>(target);
}

// Compõe o ladrilho de `on_sheet`, com as partes já ligadas, em resolução nativa e o desenha
// reduzido na janela. Deixa ligados o programa de compor e o alvo da janela.
void GpuStrokeView::State::DrawComposedTile(const TilePlace& place, const StrokeFrame& frame,
                                            const QMatrix4x4& to_window, const QRectF& on_sheet,
                                            bool reduced_levels) {
    const QPointF corner = on_sheet.topLeft();
    gl->glDisable(GL_SCISSOR_TEST);
    const QMatrix4x4 to_tile = composed.BindTarget(corner);
    gl->glUniformMatrix4fv(place.transform, 1, GL_FALSE, to_tile.constData());
    gl->glUniform2f(place.origin, static_cast<float>(corner.x()), static_cast<float>(corner.y()));
    // O ladrilho inteiro, mesmo o que sobra da folha: os níveis reduzidos leem até a borda dele.
    gl->glUniform2f(place.extent, static_cast<float>(Tile::SIZE), static_cast<float>(Tile::SIZE));
    context->DrawUnitQuad();

    gl->glBindFramebuffer(GL_FRAMEBUFFER, frame.framebuffer);
    gl->glViewport(0, 0, frame.physical_size.width(), frame.physical_size.height());
    gl->glEnable(GL_SCISSOR_TEST);
    composed.Draw(to_window, on_sheet, reduced_levels);
    gl->glUseProgram(place.program);
}

void GpuStrokeView::State::DrawTiles(const StrokeFrame& frame, const Canvas& canvas, const ViewState& view,
                                     const ResidentLayer& resident) {
    // A mesclagem não combina com filtrar as partes: nela o ladrilho fica pronto antes, nas duas vistas.
    const bool simple = sandwich.simple;
    const bool scaled = CanvasOverlayRenderer::NeedsSmoothFilter(view);
    const bool composed_first = (frame.reduced_levels || (!simple && scaled)) && composed.Ensure(*context);
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(view, QSizeF(frame.logical_size), canvas.Width(), canvas.Height(),
                                                QRectF(frame.wanted), tx_min, tx_max, ty_min, ty_max);

    gl->glBindFramebuffer(GL_FRAMEBUFFER, frame.framebuffer);
    gl->glViewport(0, 0, frame.physical_size.width(), frame.physical_size.height());
    gl->glEnable(GL_SCISSOR_TEST);
    const QRect& box = frame.physical;
    const int first_row = frame.first_row_is_top ? box.y() : frame.physical_size.height() - box.y() - box.height();
    gl->glScissor(box.x(), first_row, box.width(), box.height());

    // A linha 0 do quadro da placa é a de baixo. Para a memória, a projeção põe o topo da janela
    // nela, e a leitura de volta cai direto na ordem de linhas do QImage (como na vista pela placa).
    const float width_px = static_cast<float>(frame.logical_size.width());
    const float height_px = static_cast<float>(frame.logical_size.height());
    QMatrix4x4 projection;
    if (frame.first_row_is_top) {
        projection.ortho(0, width_px, 0, height_px, -1, 1);
    } else {
        projection.ortho(0, width_px, height_px, 0, -1, 1);
    }
    const QMatrix4x4 transform =
        projection * QMatrix4x4(CanvasGpuView::SheetToWindow(
                         view, canvas, frame.logical_size, frame.device_pixel_ratio));
    const bool smooth = !composed_first && scaled;
    const Color32 paper = canvas.PaperColor();
    if (!simple) {
        stack.Use(canvas, sandwich);
    }
    Gpu::Uniforms& places = simple ? uniforms : stack.Places();
    const TilePlace place{simple ? program : stack.Program(), places.At("transform"), places.At("origin"),
                          places.At("extent")};
    gl->glUseProgram(place.program);
    gl->glUniformMatrix4fv(place.transform, 1, GL_FALSE, transform.constData());
    gl->glUniform1f(places.At("tile_size"), static_cast<float>(Tile::SIZE));
    gl->glUniform1f(places.At("layer_opacity"), sandwich.layer_opacity);
    gl->glUniform3f(places.At("paper"), paper.r / Gpu::kChannelMax, paper.g / Gpu::kChannelMax,
                    paper.b / Gpu::kChannelMax);
    // Vista pelo processador: o contorno fica por baixo das camadas. Pela placa, por cima (adiante).
    const QColor outline(CanvasOverlayRenderer::kPaperOutlineColor);
    gl->glUniform3f(places.At("outline"), outline.redF(), outline.greenF(), outline.blueF());
    gl->glUniform1f(places.At("outline_width"), frame.outline_below ? CanvasOverlayRenderer::kPaperOutlineWidth : 0);
    if (simple) {
        PrepareSimple(smooth);
    }
    for (const auto& [key, item] : *resident.ahead) {
        if (item.tx < tx_min || item.tx > tx_max || item.ty < ty_min || item.ty > ty_max) {
            continue;
        }
        if (simple) {
            BindSimple(canvas, item.tx, item.ty, smooth);
        } else {
            stack.Bind(canvas, sandwich, item.tx, item.ty);
        }
        // Depois das outras: criar as texturas de um ladrilho novo ocupa a unidade que estiver ativa, e
        // o trecho saía sem a camada riscada até ser repintado.
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindTexture(GL_TEXTURE_2D, resident.texture);
        // O quadrado para na borda da folha: o ladrilho da ponta sobra para fora dela.
        const int32_t x = item.tx * Tile::SIZE;
        const int32_t y = item.ty * Tile::SIZE;
        const float width = static_cast<float>(std::min<int32_t>(Tile::SIZE, canvas.Width() - x));
        const float height = static_cast<float>(std::min<int32_t>(Tile::SIZE, canvas.Height() - y));
        if (composed_first) {
            DrawComposedTile(place, frame, transform, QRectF(x, y, width, height), frame.reduced_levels);
            continue;
        }
        gl->glUniform2f(place.origin, static_cast<float>(x), static_cast<float>(y));
        gl->glUniform2f(place.extent, width, height);
        context->DrawUnitQuad();
    }
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glDisable(GL_SCISSOR_TEST);
}

bool GpuStrokeView::PaintOver(QPainter& painter, const Canvas& canvas, const ViewState& view, QSize logical_size,
                              const QRect& screen_rect, const ResidentLayer& resident) {
    State& s = *state_;
    const QRect whole(QPoint(0, 0), logical_size);
    const QRect wanted = (screen_rect.isValid() && !screen_rect.isEmpty()) ? screen_rect.intersected(whole) : whole;
    if (wanted.isEmpty() || !resident.ahead || resident.ahead->empty()) {
        return true;
    }
    if (!s.context || !s.context->MakeCurrent()) {
        return false;
    }
    const ContextRelease release{s.context};
    const qreal dpr = painter.device()->devicePixelRatioF();
    const QSize physical_size = (QSizeF(logical_size) * dpr).toSize();
    const QRect physical = CanvasGpuView::PhysicalRect(wanted, dpr, physical_size);
    if (physical.isEmpty() || !s.EnsureTarget(physical_size)) {
        return false;
    }
    // Com a vista pela placa, o resto da tela é a imagem pronta reduzida por níveis: o trecho
    // riscado sai do mesmo jeito, senão as linhas finas mudam em volta do traço. Com a vista pelo
    // processador (bilinear), filtrar cada parte direto é o que combina.
    const bool view_on_gpu = CanvasGpuView::WantsGpu(view, canvas) &&
                             Gpu::Settings::CurrentStatus().view == Gpu::Backend::OpenGl;
    const StrokeFrame frame{s.target.Id(), physical_size, physical, wanted, logical_size, dpr, true, view_on_gpu,
                            !view_on_gpu};
    QOpenGLExtraFunctions* gl = s.gl;
    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.target.Id());
    gl->glEnable(GL_SCISSOR_TEST);
    gl->glScissor(physical.x(), physical.y(), physical.width(), physical.height());
    gl->glClearColor(0, 0, 0, 0);
    gl->glClear(GL_COLOR_BUFFER_BIT);
    s.DrawTiles(frame, canvas, view, resident);

    QImage region(physical.size(), QImage::Format_ARGB32_Premultiplied);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, Gpu::kBytesPerPixel);
    gl->glReadPixels(physical.x(), physical.y(), physical.width(), physical.height(), GL_BGRA, GL_UNSIGNED_BYTE,
                     region.bits());
    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Gpu::Settings::CountReadback(static_cast<uint64_t>(region.sizeInBytes()));
    if (view_on_gpu) {
        // Só onde o trecho tem ladrilho: fora dele o contorno já está na tela.
        QPainter outline_painter(&region);
        outline_painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        outline_painter.setRenderHint(QPainter::Antialiasing, true);
        outline_painter.setTransform(CanvasGpuView::SheetToWindow(view, canvas, logical_size, dpr) *
                                     QTransform::fromScale(dpr, dpr) *
                                     QTransform::fromTranslate(-physical.x(), -physical.y()));
        CanvasOverlayRenderer::DrawPaperOutline(outline_painter, canvas);
    }
    region.setDevicePixelRatio(dpr);
    painter.drawImage(QPointF(physical.topLeft()) / dpr, region);
    return true;
}

bool GpuStrokeView::State::BindSurface(const Gpu::SurfaceTarget& surface) {
    if (!surface_target || surface.generation != surface_generation) {
        surface_target.Reset(gl, context->MakeTarget(surface.texture));
        surface_generation = surface_target ? surface.generation : uint64_t{};
    }
    return static_cast<bool>(surface_target);
}

bool GpuStrokeView::PaintOnSurface(const Gpu::SurfaceTarget& surface, const Canvas& canvas, const ViewState& view,
                                   QSize logical_size, double device_pixel_ratio, const QRect& screen_rect,
                                   const ResidentLayer& resident) {
    State& s = *state_;
    const QRect physical = CanvasGpuView::PhysicalRect(screen_rect, device_pixel_ratio, surface.size);
    if (physical.isEmpty() || !resident.ahead || resident.ahead->empty()) {
        return true;
    }
    if (!s.context || !s.context->MakeCurrent()) {
        return false;
    }
    const ContextRelease release{s.context};
    if (!s.BindSurface(surface)) {
        return false;
    }
    // Sem escala nenhuma o pixel da folha cai inteiro no da janela: não há o que reduzir.
    constexpr double kUnscaledRatio = 1;
    const bool scaled = CanvasOverlayRenderer::NeedsSmoothFilter(view) || device_pixel_ratio != kUnscaledRatio;
    s.DrawTiles(StrokeFrame{s.surface_target.Id(), surface.size, physical, screen_rect, logical_size,
                            device_pixel_ratio, false, scaled, false},
                canvas, view, resident);
    s.gl->glFlush();   // o Qt compõe a textura com outro contexto
    s.gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
