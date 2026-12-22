#include "canvas_gpu_state.hpp"
#include "gpu_tile_textures.hpp"
#include "../gpu/gpu_status.hpp"
#include "canvas_overlay_renderer.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../render/tile_projection_cache.hpp"

#include <QCoreApplication>
#include <QTransform>

#if QT_CONFIG(opengl)
#include "../gpu/gpu_context.hpp"
#include "../gpu/gpu_handles.hpp"
#include <QMatrix4x4>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

const char* const kVertexShader =
    "#version 330 core\n"
    "layout(location = 0) in vec2 corner;\n"
    "uniform mat4 transform;\n"
    "uniform vec2 origin;\n"
    "uniform vec2 extent;\n"
    "uniform float tile_size;\n"
    "out vec2 uv;\n"
    "void main() {\n"
    "    uv = corner * extent / tile_size;\n"
    "    gl_Position = transform * vec4(origin + corner * extent, 0, 1);\n"
    "}\n";

const char* const kFragmentShader =
    "#version 330 core\n"
    "uniform sampler2D tile;\n"
    "uniform vec4 flat_color;\n"
    "uniform bool use_flat;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    "void main() { color = use_flat ? flat_color : texture(tile, uv); }\n";

// Contexto, programa e texturas, um só para o processo (as janelas de canvas dividem). Filho do
// QCoreApplication: morre antes da plataforma gráfica.
class GpuState : public QObject {
public:
    explicit GpuState(QObject* parent) : QObject(parent) {}
    ~GpuState() override;

    [[nodiscard]] bool Render(QImage& image, QSize physical_size, QPoint read_origin,
                              const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                              const ViewState& view, QSize logical_size, const QTransform& sheet_to_window);

private:
    [[nodiscard]] bool EnsureReady();
    [[nodiscard]] bool EnsureTarget(QSize physical_size);
    // A vista fica no processador: registra o motivo e devolve false (o que Render devolve).
    [[nodiscard]] static bool Refuse(const QString& reason);
    // Memória de vídeo que a vista segura agora: ladrilhos (com os níveis reduzidos) e o alvo.
    void ReportTextureBytes() const;
    void DrawQuad(float x, float y, float width, float height);

    Gpu::Context* context_ = nullptr;
    QOpenGLExtraFunctions* gl_ = nullptr;
    bool tried_ = false;
    bool ready_ = false;
    GLuint program_ = 0;
    Gpu::Framebuffer framebuffer_;
    Gpu::Texture target_texture_;
    QSize target_size_;
    GLint transform_at_ = -1;
    GLint origin_at_ = -1;
    GLint extent_at_ = -1;
    GLint flat_color_at_ = -1;
    GLint use_flat_at_ = -1;
    GpuTileTextures tiles_;
};

GpuState::~GpuState() {
    if (ready_ && context_ && context_->MakeCurrent()) {
        tiles_.DropAll();
        target_texture_.Reset();
        framebuffer_.Reset();
        gl_->glDeleteProgram(program_);
        context_->DoneCurrent();
    }
}

bool GpuState::EnsureReady() {
    if (tried_) {
        return ready_ && context_->MakeCurrent();
    }
    tried_ = true;
    context_ = Gpu::Context::Shared();
    if (!context_ || !context_->MakeCurrent()) {
        return false;
    }
    gl_ = context_->Gl();
    tiles_.Attach(gl_);
    program_ = context_->BuildProgram(kVertexShader, kFragmentShader);
    if (program_ == 0) {
        context_->DoneCurrent();
        return false;
    }
    transform_at_ = gl_->glGetUniformLocation(program_, "transform");
    origin_at_ = gl_->glGetUniformLocation(program_, "origin");
    extent_at_ = gl_->glGetUniformLocation(program_, "extent");
    flat_color_at_ = gl_->glGetUniformLocation(program_, "flat_color");
    use_flat_at_ = gl_->glGetUniformLocation(program_, "use_flat");
    gl_->glUseProgram(program_);
    gl_->glUniform1i(gl_->glGetUniformLocation(program_, "tile"), 0);
    gl_->glUniform1f(gl_->glGetUniformLocation(program_, "tile_size"), static_cast<float>(Tile::SIZE));
    GLuint framebuffer = 0;
    gl_->glGenFramebuffers(1, &framebuffer);
    framebuffer_.Reset(gl_, framebuffer);
    ready_ = true;
    return true;
}

bool GpuState::EnsureTarget(QSize physical_size) {
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_.Id());
    if (physical_size == target_size_) {
        return true;
    }
    if (!target_texture_) {
        target_texture_.Reset(gl_, context_->MakeTexture(GL_RGBA8, physical_size.width(), physical_size.height(),
                                                         GL_BGRA, GL_UNSIGNED_BYTE, nullptr, false));
    } else {
        gl_->glBindTexture(GL_TEXTURE_2D, target_texture_.Id());
        gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, physical_size.width(), physical_size.height(), 0,
                          GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    }
    gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target_texture_.Id(), 0);
    if (gl_->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        target_size_ = QSize();
        return false;
    }
    target_size_ = physical_size;
    return true;
}

bool GpuState::Refuse(const QString& reason) {
    Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, reason);
    return false;
}

void GpuState::ReportTextureBytes() const {
    const uint64_t target = static_cast<uint64_t>(target_size_.width()) * target_size_.height() * Gpu::kBytesPerPixel;
    Gpu::Settings::SetTextureBytes(Gpu::Front::View, tiles_.Bytes() + target);
}

void GpuState::DrawQuad(float x, float y, float width, float height) {
    gl_->glUniform2f(origin_at_, x, y);
    gl_->glUniform2f(extent_at_, width, height);
    context_->DrawUnitQuad();
}

bool GpuState::Render(QImage& image, QSize physical_size, QPoint read_origin,
                      const CanvasGpuView::TileCache& tiles, const Canvas& canvas, const ViewState& view,
                      QSize logical_size, const QTransform& sheet_to_window) {
    if (image.format() != QImage::Format_ARGB32_Premultiplied ||
        image.bytesPerLine() != image.width() * Gpu::kBytesPerPixel) {
        return Refuse(QStringLiteral("imagem de destino em formato inesperado"));
    }
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(view, QSizeF(logical_size), canvas.Width(), canvas.Height(),
                                                tx_min, tx_max, ty_min, ty_max);
    if (!EnsureReady()) {
        return Refuse(QStringLiteral("OpenGL de mesa indisponível"));
    }
    // Teto único de memória de vídeo: a vista não pode somar ao que o carimbo já segura acima do
    // que a placa tem. A conta usa as posições à vista que ainda não têm textura, o que a vista já
    // segura (inclusive a reserva) e o alvo desta leitura.
    tiles_.BeginFrame();
    size_t missing_textures = 0;
    for (int32_t ty = ty_min; ty <= ty_max; ++ty) {
        for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
            // O que já tem textura fica marcado como à vista: não sai na limpeza abaixo.
            if (tiles.find(MakeTileKey(tx, ty)) != tiles.end() &&
                !tiles_.Touch(GpuTileTextures::PlaceKey(canvas, tx, ty))) {
                ++missing_textures;
            }
        }
    }
    const uint64_t target_bytes =
        static_cast<uint64_t>(physical_size.width()) * physical_size.height() * Gpu::kBytesPerPixel;
    const uint64_t stamp_bytes = Gpu::Settings::TextureBytes(Gpu::Front::Stamp);
    const uint64_t budget = context_->MemoryBudgetBytes();
    if (tiles_.Bytes(missing_textures) + target_bytes + stamp_bytes > budget) {
        tiles_.DropUnused();   // primeiro abre espaço: o que não está à vista sai
    }
    if (tiles_.Bytes(missing_textures) + target_bytes + Gpu::Settings::TextureBytes(Gpu::Front::Stamp) > budget) {
        // Depois pede de volta o que o carimbo guardava para o próximo traço.
        Gpu::Context::ReclaimIdle();
        if (!context_->MakeCurrent()) {
            return Refuse(QStringLiteral("OpenGL de mesa indisponível"));
        }
    }
    if (tiles_.Bytes(missing_textures) + target_bytes + Gpu::Settings::TextureBytes(Gpu::Front::Stamp) > budget) {
        // Nem só com o que está à vista cabe: a vista não desenha e devolve tudo que segurava.
        tiles_.DropAll();
        ReportTextureBytes();
        context_->DoneCurrent();
        return Refuse(QStringLiteral("a vista não cabe no teto único de memória de vídeo da placa"));
    }
    if (!EnsureTarget(physical_size)) {
        context_->DoneCurrent();
        return Refuse(QStringLiteral("a placa recusou o alvo de desenho"));
    }

    // A linha 0 do quadro da placa é a de baixo; a projeção põe o topo da janela nela, e a leitura
    // de volta cai direto na ordem de linhas do QImage.
    QMatrix4x4 projection;
    projection.ortho(0, static_cast<float>(logical_size.width()), 0,
                     static_cast<float>(logical_size.height()), -1, 1);
    const QMatrix4x4 transform = projection * QMatrix4x4(sheet_to_window);

    const QColor workspace = CanvasOverlayRenderer::WorkspaceColor();
    gl_->glViewport(0, 0, physical_size.width(), physical_size.height());
    // Só o trecho que vai voltar para a memória é desenhado (na repintura do traço é a vizinhança
    // do carimbo); na vista inteira o recorte é o quadro todo.
    gl_->glEnable(GL_SCISSOR_TEST);
    gl_->glScissor(read_origin.x(), read_origin.y(), image.width(), image.height());
    gl_->glClearColor(workspace.redF(), workspace.greenF(), workspace.blueF(), 1);
    gl_->glClear(GL_COLOR_BUFFER_BIT);
    gl_->glEnable(GL_BLEND);
    gl_->glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // ladrilhos pré-multiplicados
    gl_->glUseProgram(program_);
    gl_->glUniformMatrix4fv(transform_at_, 1, GL_FALSE, transform.constData());
    gl_->glActiveTexture(GL_TEXTURE0);

    const Color32 paper = canvas.PaperColor();
    gl_->glUniform1i(use_flat_at_, 1);
    gl_->glUniform4f(flat_color_at_, paper.r / Gpu::kChannelMax, paper.g / Gpu::kChannelMax,
                     paper.b / Gpu::kChannelMax, 1);
    DrawQuad(0, 0, static_cast<float>(canvas.Width()), static_cast<float>(canvas.Height()));

    gl_->glUniform1i(use_flat_at_, 0);
    bool drew_all = true;
    for (int32_t ty = ty_min; ty <= ty_max && drew_all; ++ty) {
        for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
            const auto it = tiles.find(MakeTileKey(tx, ty));
            if (it == tiles.end()) {
                continue;
            }
            const QImage& tile_image = it->second;
            if (tile_image.format() != QImage::Format_ARGB32_Premultiplied ||
                tile_image.width() != Tile::SIZE || tile_image.height() != Tile::SIZE) {
                drew_all = false;
                break;
            }
            // O quadrado para na borda da folha: o ladrilho da ponta sobra para fora dela.
            const int32_t x = tx * Tile::SIZE;
            const int32_t y = ty * Tile::SIZE;
            const int32_t width = std::min<int32_t>(Tile::SIZE, canvas.Width() - x);
            const int32_t height = std::min<int32_t>(Tile::SIZE, canvas.Height() - y);
            gl_->glBindTexture(GL_TEXTURE_2D, tiles_.TextureFor(GpuTileTextures::PlaceKey(canvas, tx, ty), tile_image));
            DrawQuad(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                     static_cast<float>(height));
        }
    }
    if (drew_all) {
        gl_->glPixelStorei(GL_PACK_ALIGNMENT, Gpu::kBytesPerPixel);
        gl_->glReadPixels(read_origin.x(), read_origin.y(), image.width(), image.height(), GL_BGRA,
                          GL_UNSIGNED_BYTE, image.bits());
        Gpu::Settings::CountReadback(static_cast<uint64_t>(image.sizeInBytes()));
    }
    gl_->glDisable(GL_SCISSOR_TEST);
    tiles_.DropStale();
    ReportTextureBytes();
    context_->DoneCurrent();
    return drew_all || Refuse(QStringLiteral("ladrilho composto em formato inesperado"));
}

GpuState* State() {
    static GpuState* state = nullptr;
    if (!state && QCoreApplication::instance()) {
        state = new GpuState(QCoreApplication::instance());
        QObject::connect(state, &QObject::destroyed, [] { state = nullptr; });
    }
    return state;
}


} // namespace

bool RenderViewWithGpu(QImage& image, QSize physical_size, QPoint read_origin,
                       const CanvasGpuView::TileCache& tiles, const Canvas& canvas, const ViewState& view,
                       QSize logical_size, const QTransform& sheet_to_window) {
    GpuState* state = State();
    return state && state->Render(image, physical_size, read_origin, tiles, canvas, view, logical_size,
                                  sheet_to_window);
}

} // namespace Draw

#else // sem OpenGL neste Qt: a vista fica sempre no caminho de sempre

namespace Draw {

bool RenderViewWithGpu(QImage&, QSize, QPoint, const CanvasGpuView::TileCache&, const Canvas&,
                       const ViewState&, QSize, const QTransform&) {
    return false;
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
