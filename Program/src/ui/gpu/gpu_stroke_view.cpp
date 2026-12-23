#include "gpu_stroke_view.hpp"
#include "gpu_stroke_view_state.hpp"
#include "gpu_stroke_shaders.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../canvas/canvas_gpu_view.hpp"
#include "gpu_status.hpp"

#include <vector>

namespace Draw {

const char* GpuStrokeView::WhyNot(const Canvas& canvas, const Layer& layer, const ViewState& view) {
    if (const char* why = CanvasGpuView::WhyDocumentNotGpu(view, canvas)) {
        return why;
    }
    const LayerSandwich sandwich = ResolveLayerSandwich(canvas, layer);
    return sandwich.valid ? nullptr : sandwich.why_not;
}

#if QT_CONFIG(opengl)

namespace {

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

bool GpuStrokeView::State::EnsureProgram() {
    if (!program_tried) {
        program_tried = true;
        program = context->BuildProgram(GpuDab::kTileVertexShader, GpuDab::kTileFragmentShader);
        uniforms = Gpu::Uniforms(gl, program);
        if (program != 0) {
            has_below_at = uniforms.At("has_below");
            has_above_at = uniforms.At("has_above");
        }
    }
    return program != 0;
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

void GpuStrokeView::State::DropParts() {
    parts.clear();
    stack.Clear();
}

// A pilha só de camadas Normal: três partes, filtradas aqui mesmo quando `smooth`.
void GpuStrokeView::State::PrepareSimple(bool smooth) {
    gl->glUniform1i(uniforms.At("smooth_filter"), smooth ? 1 : 0);
    gl->glUniform1i(uniforms.At("layer"), 0);
    gl->glUniform1i(uniforms.At("below"), 1);
    gl->glUniform1i(uniforms.At("above"), 2);
}

void GpuStrokeView::State::BindSimple(const Canvas& canvas, int32_t tx, int32_t ty, bool smooth) {
    const GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    TileParts& parts = PartsOf(canvas, tx, ty, smooth);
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
    gl->glUniform1i(has_below_at, parts.below ? 1 : 0);
    gl->glUniform1i(has_above_at, parts.above ? 1 : 0);
}

GpuStrokeView::GpuStrokeView() : state_(std::make_unique<State>()) {}
GpuStrokeView::~GpuStrokeView() = default;

bool GpuStrokeView::Begin(const Canvas& canvas, const Layer& layer, uint64_t held_bytes) {
    State& s = *state_;
    s.sandwich = ResolveLayerSandwich(canvas, layer);
    Gpu::Context* context = Gpu::Context::Shared();
    if (!s.sandwich.valid || !context || !context->MakeCurrent()) {
        return false;
    }
    const ContextRelease release{context};
    if (!s.sandwich.simple &&
        held_bytes + GpuStackTiles::WorstCaseBytes(canvas, s.sandwich) > context->MemoryBudgetBytes()) {
        return false;
    }
    s.context = context;
    s.gl = context->Gl();
    s.below_filter = s.sandwich.has_below ? SandwichBelowFilter(canvas, s.sandwich) : LayerFilter{};
    s.above_filter = s.sandwich.has_above ? SandwichAboveFilter(canvas, s.sandwich) : LayerFilter{};
    s.DropParts();
    // Com escala, a pilha com mesclagem precisa do ladrilho pronto antes de filtrar: reserva já.
    return s.sandwich.simple ? s.EnsureProgram()
                             : s.stack.Begin(*context, canvas, s.sandwich) && s.composed.Ensure(*context);
}

void GpuStrokeView::WarmUp(Gpu::Context& context) {
    State& s = *state_;
    s.context = &context;
    s.gl = context.Gl();
    (void)s.EnsureProgram();   // se falhar, Begin recusa o traço residente com o mesmo resultado
    (void)s.composed.Ensure(context);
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
    uint64_t bytes = s.composed.TextureBytes() + s.stack.TextureBytes();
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

#else // sem OpenGL neste Qt: nenhum traço fica residente

struct GpuStrokeView::State {};
GpuStrokeView::GpuStrokeView() : state_(std::make_unique<State>()) {}
GpuStrokeView::~GpuStrokeView() = default;
bool GpuStrokeView::Begin(const Canvas&, const Layer&, uint64_t) { return false; }
void GpuStrokeView::WarmUp(Gpu::Context&) {}
void GpuStrokeView::End() {}
bool GpuStrokeView::PaintOver(QPainter&, const Canvas&, const ViewState&, QSize, const QRect&, const ResidentLayer&) {
    return false;
}
bool GpuStrokeView::PaintOnSurface(const Gpu::SurfaceTarget&, const Canvas&, const ViewState&, QSize, double,
                                   const QRect&, const ResidentLayer&) {
    return false;
}
uint64_t GpuStrokeView::TextureBytes() const noexcept { return 0; }

#endif // QT_CONFIG(opengl)

} // namespace Draw
