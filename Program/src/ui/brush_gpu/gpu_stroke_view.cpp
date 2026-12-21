#include "gpu_stroke_view.hpp"
#include "gpu_stroke_shaders.hpp"
#include "../../brush/brush_tile_stamper.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../canvas/canvas_gpu_view.hpp"
#include "../canvas/canvas_overlay_renderer.hpp"
#include "../gpu/gpu_context.hpp"
#include "../gpu/gpu_status.hpp"

#include <QImage>
#include <QMatrix4x4>
#include <QPainter>
#include <QTransform>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

constexpr uint8_t kOpaqueAlpha = 255;

} // namespace

const char* GpuStrokeView::WhyNot(const Canvas& canvas, const Layer& layer, const ViewState& view) noexcept {
    if (view.grayscale_view) {
        return "vista em preto e branco";
    }
    if (canvas.PaperColor().a != kOpaqueAlpha) {
        return "papel transparente";
    }
    const LayerSandwich sandwich = ResolveLayerSandwich(canvas, layer);
    return sandwich.valid ? nullptr : sandwich.why_not;
}

#if QT_CONFIG(opengl)

namespace {

constexpr int kBytesPerPixel = 4;
constexpr float kChannelMax = 255;

// Camadas de baixo e de cima de um ladrilho, como textura (0 = nada toca o ladrilho nessa parte).
struct TileParts {
    GLuint below = 0;
    GLuint above = 0;
};

// RGBA reto -> pré-multiplicado, no lugar (a placa filtra a textura; reto, a borda transparente
// puxaria a cor para o que estiver nos canais de um pixel invisível).
void Premultiply(std::vector<Color32>& pixels) noexcept {
    for (Color32& p : pixels) {
        p.r = static_cast<uint8_t>((p.r * p.a + kOpaqueAlpha / 2) / kOpaqueAlpha);
        p.g = static_cast<uint8_t>((p.g * p.a + kOpaqueAlpha / 2) / kOpaqueAlpha);
        p.b = static_cast<uint8_t>((p.b * p.a + kOpaqueAlpha / 2) / kOpaqueAlpha);
    }
}

} // namespace

struct GpuStrokeView::State {
    Gpu::Context* context = nullptr;
    QOpenGLExtraFunctions* gl = nullptr;
    GLuint program = 0;
    Gpu::Uniforms uniforms;
    bool program_tried = false;
    GLuint target_texture = 0;
    GLuint target = 0;
    QSize target_size;
    LayerSandwich sandwich;
    std::unordered_map<uint64_t, TileParts> parts;
    std::vector<TileRef> scratch_refs;
    std::vector<Color32> scratch_pixels;

    [[nodiscard]] bool EnsureProgram();
    [[nodiscard]] bool EnsureTarget(QSize physical_size);
    [[nodiscard]] GLuint Upload(bool has_content);
    [[nodiscard]] const TileParts& PartsOf(const Canvas& canvas, int32_t tx, int32_t ty);
    void DropParts();
};

bool GpuStrokeView::State::EnsureProgram() {
    if (!program_tried) {
        program_tried = true;
        program = context->BuildProgram(GpuDab::kTileVertexShader, GpuDab::kTileFragmentShader);
        uniforms = Gpu::Uniforms(gl, program);
    }
    return program != 0;
}

bool GpuStrokeView::State::EnsureTarget(QSize physical_size) {
    if (target != 0 && target_size == physical_size) {
        return true;
    }
    if (target != 0) {
        gl->glDeleteFramebuffers(1, &target);
        gl->glDeleteTextures(1, &target_texture);
    }
    target_texture = context->MakeTexture(GL_RGBA8, physical_size.width(), physical_size.height(), GL_BGRA,
                                          GL_UNSIGNED_BYTE, nullptr, false);
    target = context->MakeTarget(target_texture);
    target_size = target != 0 ? physical_size : QSize();
    return target != 0;
}

// `scratch_pixels` (reto) vira uma textura pré-multiplicada com filtro; sem conteúdo, nenhuma.
GLuint GpuStrokeView::State::Upload(bool has_content) {
    if (!has_content) {
        return 0;
    }
    Premultiply(scratch_pixels);
    return context->MakeTexture(GL_RGBA8, Tile::SIZE, Tile::SIZE, GL_RGBA, GL_UNSIGNED_BYTE, scratch_pixels.data(),
                                true);
}

const TileParts& GpuStrokeView::State::PartsOf(const Canvas& canvas, int32_t tx, int32_t ty) {
    const auto [slot, is_new] = parts.try_emplace(MakeTileKey(tx, ty));
    if (!is_new) {
        return slot->second;
    }
    scratch_pixels.resize(Tile::PIXEL_COUNT);
    if (sandwich.has_below) {
        slot->second.below = Upload(ComposeSandwichBelow(canvas, sandwich, tx, ty, scratch_refs, scratch_pixels.data()));
    }
    if (sandwich.has_above) {
        slot->second.above = Upload(ComposeSandwichAbove(canvas, sandwich, tx, ty, scratch_refs, scratch_pixels.data()));
    }
    return slot->second;
}

void GpuStrokeView::State::DropParts() {
    for (const auto& [key, tile] : parts) {
        if (tile.below != 0) {
            gl->glDeleteTextures(1, &tile.below);
        }
        if (tile.above != 0) {
            gl->glDeleteTextures(1, &tile.above);
        }
    }
    parts.clear();
}

GpuStrokeView::GpuStrokeView() : state_(std::make_unique<State>()) {}
GpuStrokeView::~GpuStrokeView() = default;

bool GpuStrokeView::Begin(const Canvas& canvas, const Layer& layer) {
    State& s = *state_;
    s.sandwich = ResolveLayerSandwich(canvas, layer);
    s.context = Gpu::Context::Shared();
    if (!s.sandwich.valid || !s.context || !s.context->MakeCurrent()) {
        return false;
    }
    s.gl = s.context->Gl();
    s.DropParts();
    return s.EnsureProgram();
}

void GpuStrokeView::End() {
    State& s = *state_;
    if (s.context && s.gl && s.context->MakeCurrent()) {
        s.DropParts();
    }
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
    const qreal dpr = painter.device()->devicePixelRatioF();
    const QSize physical_size = (QSizeF(logical_size) * dpr).toSize();
    const QRect physical = QRectF(wanted.x() * dpr, wanted.y() * dpr, wanted.width() * dpr, wanted.height() * dpr)
                               .toAlignedRect()
                               .intersected(QRect(QPoint(0, 0), physical_size));
    if (physical.isEmpty() || !s.EnsureTarget(physical_size)) {
        return false;
    }
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(view, QSizeF(logical_size), canvas.Width(), canvas.Height(),
                                                QRectF(wanted), tx_min, tx_max, ty_min, ty_max);

    QOpenGLExtraFunctions* gl = s.gl;
    gl->glBindFramebuffer(GL_FRAMEBUFFER, s.target);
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
    const bool smooth = CanvasOverlayRenderer::NeedsSmoothFilter(view);
    const Color32 paper = canvas.PaperColor();
    Gpu::Uniforms& u = s.uniforms;
    gl->glUniformMatrix4fv(u.At("transform"), 1, GL_FALSE, transform.constData());
    gl->glUniform1f(u.At("tile_size"), static_cast<float>(Tile::SIZE));
    gl->glUniform1i(u.At("smooth_filter"), smooth ? 1 : 0);
    gl->glUniform1f(u.At("layer_opacity"), s.sandwich.layer_opacity);
    gl->glUniform3f(u.At("paper"), paper.r / kChannelMax, paper.g / kChannelMax, paper.b / kChannelMax);
    gl->glUniform1i(u.At("layer"), 0);
    gl->glUniform1i(u.At("below"), 1);
    gl->glUniform1i(u.At("above"), 2);
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, resident.texture);

    const GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    for (const auto& [key, item] : *resident.ahead) {
        if (item.tx < tx_min || item.tx > tx_max || item.ty < ty_min || item.ty > ty_max) {
            continue;
        }
        const TileParts& parts = s.PartsOf(canvas, item.tx, item.ty);
        const GLuint textures[] = {parts.below, parts.above};
        for (int i = 0; i < 2; ++i) {
            gl->glActiveTexture(GL_TEXTURE1 + i);
            gl->glBindTexture(GL_TEXTURE_2D, textures[i]);
            if (textures[i] != 0) {
                gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
                gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
            }
        }
        gl->glUniform1i(u.At("has_below"), parts.below != 0 ? 1 : 0);
        gl->glUniform1i(u.At("has_above"), parts.above != 0 ? 1 : 0);
        // O quadrado para na borda da folha: o ladrilho da ponta sobra para fora dela.
        const int32_t x = item.tx * Tile::SIZE;
        const int32_t y = item.ty * Tile::SIZE;
        gl->glUniform2f(u.At("origin"), static_cast<float>(x), static_cast<float>(y));
        gl->glUniform2f(u.At("extent"), static_cast<float>(std::min<int32_t>(Tile::SIZE, canvas.Width() - x)),
                        static_cast<float>(std::min<int32_t>(Tile::SIZE, canvas.Height() - y)));
        s.context->DrawUnitQuad();
    }
    gl->glActiveTexture(GL_TEXTURE0);

    QImage region(physical.size(), QImage::Format_ARGB32_Premultiplied);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, kBytesPerPixel);
    gl->glReadPixels(physical.x(), physical.y(), physical.width(), physical.height(), GL_BGRA, GL_UNSIGNED_BYTE,
                     region.bits());
    gl->glDisable(GL_SCISSOR_TEST);
    Gpu::Settings::CountReadback(static_cast<uint64_t>(region.sizeInBytes()));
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

#endif // QT_CONFIG(opengl)

} // namespace Draw
