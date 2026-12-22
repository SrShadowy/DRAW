#include "gpu_stroke_view.hpp"
#include "gpu_stroke_shaders.hpp"
#include "gpu_layer_session.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../canvas/canvas_gpu_view.hpp"
#include "../canvas/canvas_overlay_renderer.hpp"
#include "gpu_context.hpp"
#include "gpu_composed_tile.hpp"
#include "gpu_handles.hpp"
#include "gpu_status.hpp"

#include <QImage>
#include <QMatrix4x4>
#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <vector>

namespace Draw {

const char* GpuStrokeView::WhyNot(const Canvas& canvas, const Layer& layer, const ViewState& view) noexcept {
    if (const char* why = CanvasGpuView::WhyDocumentNotGpu(view, canvas)) {
        return why;
    }
    const LayerSandwich sandwich = ResolveLayerSandwich(canvas, layer);
    return sandwich.valid ? nullptr : sandwich.why_not;
}

#if QT_CONFIG(opengl)

namespace {

// Devolve o contexto à plataforma ao sair do escopo, inclusive nos retornos de falha.
struct ContextRelease {
    Gpu::Context* context = nullptr;
    ~ContextRelease() {
        if (context) {
            context->DoneCurrent();
        }
    }
};

// Camadas de baixo e de cima de um ladrilho, como textura (0 = nada toca o ladrilho nessa parte).
struct TileParts {
    Gpu::Texture below;
    Gpu::Texture above;
    bool smooth = false;   // filtro com que as texturas estão configuradas agora
};

// RGBA reto -> pré-multiplicado, no lugar (a placa filtra a textura; reto, a borda transparente
// puxaria a cor para o que estiver nos canais de um pixel invisível).
void Premultiply(std::vector<Color32>& pixels) noexcept {
    for (Color32& p : pixels) {
        p.r = static_cast<uint8_t>((p.r * p.a + Gpu::kOpaqueAlpha / 2) / Gpu::kOpaqueAlpha);
        p.g = static_cast<uint8_t>((p.g * p.a + Gpu::kOpaqueAlpha / 2) / Gpu::kOpaqueAlpha);
        p.b = static_cast<uint8_t>((p.b * p.a + Gpu::kOpaqueAlpha / 2) / Gpu::kOpaqueAlpha);
    }
}

} // namespace

struct GpuStrokeView::State {
    Gpu::Context* context = nullptr;
    QOpenGLExtraFunctions* gl = nullptr;
    GLuint program = 0;
    Gpu::Uniforms uniforms;
    GLint transform_at = -1;
    GLint tile_size_at = -1;
    GLint smooth_filter_at = -1;
    GLint layer_opacity_at = -1;
    GLint paper_at = -1;
    GLint outline_at = -1;
    GLint outline_width_at = -1;
    GLint layer_at = -1;
    GLint below_at = -1;
    GLint above_at = -1;
    GLint has_below_at = -1;
    GLint has_above_at = -1;
    GLint origin_at = -1;
    GLint extent_at = -1;
    bool program_tried = false;
    GpuComposedTile composed;
    Gpu::Texture target_texture;
    Gpu::Framebuffer target;
    QSize target_size;
    LayerSandwich sandwich;
    LayerFilter below_filter;
    LayerFilter above_filter;
    std::unordered_map<uint64_t, TileParts> parts;
    std::vector<TileRef> scratch_refs;
    std::vector<Color32> scratch_pixels;

    [[nodiscard]] bool EnsureProgram();
    [[nodiscard]] bool EnsureTarget(QSize physical_size);
    void DrawComposedTile(const QMatrix4x4& to_window, QSize physical_size, const QRectF& on_sheet);
    [[nodiscard]] GLuint Upload(bool has_content, bool smooth);
    [[nodiscard]] TileParts& PartsOf(const Canvas& canvas, int32_t tx, int32_t ty, bool smooth);
    void DropParts();
};

bool GpuStrokeView::State::EnsureProgram() {
    if (!program_tried) {
        program_tried = true;
        program = context->BuildProgram(GpuDab::kTileVertexShader, GpuDab::kTileFragmentShader);
        uniforms = Gpu::Uniforms(gl, program);
        if (program != 0) {
            transform_at = uniforms.At("transform");
            tile_size_at = uniforms.At("tile_size");
            smooth_filter_at = uniforms.At("smooth_filter");
            layer_opacity_at = uniforms.At("layer_opacity");
            paper_at = uniforms.At("paper");
            outline_at = uniforms.At("outline");
            outline_width_at = uniforms.At("outline_width");
            layer_at = uniforms.At("layer");
            below_at = uniforms.At("below");
            above_at = uniforms.At("above");
            has_below_at = uniforms.At("has_below");
            has_above_at = uniforms.At("has_above");
            origin_at = uniforms.At("origin");
            extent_at = uniforms.At("extent");
        }
    }
    return program != 0;
}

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
void GpuStrokeView::State::DrawComposedTile(const QMatrix4x4& to_window, QSize physical_size, const QRectF& on_sheet) {
    const QPointF corner = on_sheet.topLeft();
    gl->glDisable(GL_SCISSOR_TEST);
    const QMatrix4x4 to_tile = composed.BindTarget(corner);
    gl->glUniformMatrix4fv(transform_at, 1, GL_FALSE, to_tile.constData());
    gl->glUniform2f(origin_at, static_cast<float>(corner.x()), static_cast<float>(corner.y()));
    // O ladrilho inteiro, mesmo o que sobra da folha: os níveis reduzidos leem até a borda dele.
    gl->glUniform2f(extent_at, static_cast<float>(Tile::SIZE), static_cast<float>(Tile::SIZE));
    context->DrawUnitQuad();

    gl->glBindFramebuffer(GL_FRAMEBUFFER, target.Id());
    gl->glViewport(0, 0, physical_size.width(), physical_size.height());
    gl->glEnable(GL_SCISSOR_TEST);
    composed.Draw(to_window, on_sheet);
    gl->glUseProgram(program);
}

// `scratch_pixels` (reto) vira uma textura pré-multiplicada com filtro; sem conteúdo, nenhuma.
GLuint GpuStrokeView::State::Upload(bool has_content, bool smooth) {
    if (!has_content) {
        return 0;
    }
    Premultiply(scratch_pixels);
    return context->MakeTexture(GL_RGBA8, Tile::SIZE, Tile::SIZE, GL_RGBA, GL_UNSIGNED_BYTE, scratch_pixels.data(),
                                smooth);
}

TileParts& GpuStrokeView::State::PartsOf(const Canvas& canvas, int32_t tx, int32_t ty, bool smooth) {
    const auto [slot, is_new] = parts.try_emplace(MakeTileKey(tx, ty));
    if (!is_new) {
        return slot->second;
    }
    scratch_pixels.resize(Tile::PIXEL_COUNT);
    if (sandwich.has_below) {
        const bool has_content =
            Renderer::ComposeTileStraight(canvas, tx, ty, below_filter, scratch_refs, scratch_pixels.data());
        slot->second.below.Reset(gl, Upload(has_content, smooth));
    }
    if (sandwich.has_above) {
        const bool has_content =
            Renderer::ComposeTileStraight(canvas, tx, ty, above_filter, scratch_refs, scratch_pixels.data());
        slot->second.above.Reset(gl, Upload(has_content, smooth));
    }
    slot->second.smooth = smooth;
    return slot->second;
}

void GpuStrokeView::State::DropParts() { parts.clear(); }

GpuStrokeView::GpuStrokeView() : state_(std::make_unique<State>()) {}
GpuStrokeView::~GpuStrokeView() = default;

bool GpuStrokeView::Begin(const Canvas& canvas, const Layer& layer) {
    State& s = *state_;
    s.sandwich = ResolveLayerSandwich(canvas, layer);
    Gpu::Context* context = Gpu::Context::Shared();
    if (!s.sandwich.valid || !context || !context->MakeCurrent()) {
        return false;
    }
    const ContextRelease release{context};
    s.context = context;
    s.gl = context->Gl();
    s.below_filter = s.sandwich.has_below ? SandwichBelowFilter(canvas, s.sandwich) : LayerFilter{};
    s.above_filter = s.sandwich.has_above ? SandwichAboveFilter(canvas, s.sandwich) : LayerFilter{};
    s.DropParts();
    return s.EnsureProgram();
}

void GpuStrokeView::End() {
    State& s = *state_;
    if (s.context && s.gl && s.context->MakeCurrent()) {
        const ContextRelease release{s.context};
        s.DropParts();
        s.gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

uint64_t GpuStrokeView::TextureBytes() const noexcept {
    const State& s = *state_;
    uint64_t bytes = s.composed.TextureBytes();
    if (s.target) {
        bytes += static_cast<uint64_t>(s.target_size.width()) * static_cast<uint64_t>(s.target_size.height()) *
                 Gpu::kBytesPerPixel;
    }
    for (const auto& [key, tile] : s.parts) {
        if (tile.below) {
            bytes += Tile::BYTE_SIZE;
        }
        if (tile.above) {
            bytes += Tile::BYTE_SIZE;
        }
    }
    return bytes;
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
    const QRect physical = QRectF(wanted.x() * dpr, wanted.y() * dpr, wanted.width() * dpr, wanted.height() * dpr)
                               .toAlignedRect()
                               .intersected(QRect(QPoint(0, 0), physical_size));
    if (physical.isEmpty() || !s.EnsureTarget(physical_size)) {
        return false;
    }
    // Com a vista pela placa, o resto da tela é a imagem pronta reduzida por níveis: o trecho
    // riscado sai do mesmo jeito, senão as linhas finas mudam em volta do traço. Com a vista pelo
    // processador (bilinear), filtrar cada parte direto é o que combina.
    const bool view_on_gpu = CanvasGpuView::WantsGpu(view, canvas) &&
                             Gpu::Settings::CurrentStatus().view == Gpu::Backend::OpenGl;
    const bool composed_first = view_on_gpu && s.composed.Ensure(*s.context);
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(view, QSizeF(logical_size), canvas.Width(), canvas.Height(),
                                                QRectF(wanted), tx_min, tx_max, ty_min, ty_max);

    QOpenGLExtraFunctions* gl = s.gl;
    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.target.Id());
    gl->glViewport(0, 0, physical_size.width(), physical_size.height());
    gl->glEnable(GL_SCISSOR_TEST);
    gl->glScissor(physical.x(), physical.y(), physical.width(), physical.height());
    gl->glClearColor(0, 0, 0, 0);
    gl->glClear(GL_COLOR_BUFFER_BIT);
    gl->glUseProgram(s.program);

    // A linha 0 do quadro da placa é a de baixo; a projeção põe o topo da janela nela, e a leitura
    // de volta cai direto na ordem de linhas do QImage (como na vista pela placa).
    QMatrix4x4 projection;
    projection.ortho(0, static_cast<float>(logical_size.width()), 0, static_cast<float>(logical_size.height()), -1, 1);
    const QMatrix4x4 transform =
        projection * QMatrix4x4(CanvasGpuView::SheetToWindow(view, canvas, logical_size, dpr));
    const bool smooth = !composed_first && CanvasOverlayRenderer::NeedsSmoothFilter(view);
    const Color32 paper = canvas.PaperColor();
    gl->glUniformMatrix4fv(s.transform_at, 1, GL_FALSE, transform.constData());
    gl->glUniform1f(s.tile_size_at, static_cast<float>(Tile::SIZE));
    gl->glUniform1i(s.smooth_filter_at, smooth ? 1 : 0);
    gl->glUniform1f(s.layer_opacity_at, s.sandwich.layer_opacity);
    gl->glUniform3f(s.paper_at, paper.r / Gpu::kChannelMax, paper.g / Gpu::kChannelMax, paper.b / Gpu::kChannelMax);
    // Vista pelo processador: o contorno fica por baixo das camadas. Pela placa, por cima (adiante).
    const QColor outline(CanvasOverlayRenderer::kPaperOutlineColor);
    gl->glUniform3f(s.outline_at, outline.redF(), outline.greenF(), outline.blueF());
    gl->glUniform1f(s.outline_width_at, view_on_gpu ? 0 : CanvasOverlayRenderer::kPaperOutlineWidth);
    gl->glUniform1i(s.layer_at, 0);
    gl->glUniform1i(s.below_at, 1);
    gl->glUniform1i(s.above_at, 2);
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, resident.texture);

    const GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    for (const auto& [key, item] : *resident.ahead) {
        if (item.tx < tx_min || item.tx > tx_max || item.ty < ty_min || item.ty > ty_max) {
            continue;
        }
        TileParts& parts = s.PartsOf(canvas, item.tx, item.ty, smooth);
        const GLuint textures[] = {parts.below.Id(), parts.above.Id()};
        for (int i = 0; i < 2; ++i) {
            gl->glActiveTexture(GL_TEXTURE1 + i);
            gl->glBindTexture(GL_TEXTURE_2D, textures[i]);
            if (textures[i] != 0 && parts.smooth != smooth) {
                gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
                gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
            }
        }
        parts.smooth = smooth;
        gl->glUniform1i(s.has_below_at, parts.below ? 1 : 0);
        gl->glUniform1i(s.has_above_at, parts.above ? 1 : 0);
        // O quadrado para na borda da folha: o ladrilho da ponta sobra para fora dela.
        const int32_t x = item.tx * Tile::SIZE;
        const int32_t y = item.ty * Tile::SIZE;
        const float width = static_cast<float>(std::min<int32_t>(Tile::SIZE, canvas.Width() - x));
        const float height = static_cast<float>(std::min<int32_t>(Tile::SIZE, canvas.Height() - y));
        if (composed_first) {
            s.DrawComposedTile(transform, physical_size, QRectF(x, y, width, height));
            continue;
        }
        gl->glUniform2f(s.origin_at, static_cast<float>(x), static_cast<float>(y));
        gl->glUniform2f(s.extent_at, width, height);
        s.context->DrawUnitQuad();
    }
    gl->glActiveTexture(GL_TEXTURE0);

    QImage region(physical.size(), QImage::Format_ARGB32_Premultiplied);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, Gpu::kBytesPerPixel);
    gl->glReadPixels(physical.x(), physical.y(), physical.width(), physical.height(), GL_BGRA, GL_UNSIGNED_BYTE,
                     region.bits());
    gl->glDisable(GL_SCISSOR_TEST);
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

#else // sem OpenGL neste Qt: nenhum traço fica residente

struct GpuStrokeView::State {};
GpuStrokeView::GpuStrokeView() : state_(std::make_unique<State>()) {}
GpuStrokeView::~GpuStrokeView() = default;
bool GpuStrokeView::Begin(const Canvas&, const Layer&) { return false; }
void GpuStrokeView::End() {}
bool GpuStrokeView::PaintOver(QPainter&, const Canvas&, const ViewState&, QSize, const QRect&, const ResidentLayer&) {
    return false;
}
uint64_t GpuStrokeView::TextureBytes() const noexcept { return 0; }

#endif // QT_CONFIG(opengl)

} // namespace Draw
