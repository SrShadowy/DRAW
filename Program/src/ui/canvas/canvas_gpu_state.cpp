#include "canvas_gpu_state.hpp"
#include "../gpu/gpu_status.hpp"
#include "canvas_overlay_renderer.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../render/tile_projection_cache.hpp"

#include <QCoreApplication>
#include <QTransform>

#if QT_CONFIG(opengl)
#include "../gpu/gpu_context.hpp"
#include <QMatrix4x4>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

// Os níveis reduzidos de uma textura somam um terço dela.
constexpr uint64_t kMipNumerator = 4;
constexpr uint64_t kMipDenominator = 3;
// Textura sem uso por este tanto de quadros volta para a reserva.
constexpr uint64_t kStaleFrames = 120;
constexpr size_t kMaxSpareTextures = 64;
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

struct TileTexture {
    GLuint id = 0;
    uint64_t last_frame = 0;
};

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
    [[nodiscard]] GLuint TextureFor(const QImage& tile_image);
    // A vista fica no processador: registra o motivo e devolve false (o que Render devolve).
    [[nodiscard]] static bool Refuse(const QString& reason);
    // Memória de vídeo que a vista segura agora: ladrilhos (com os níveis reduzidos) e o alvo.
    void ReportTextureBytes() const;
    void DrawQuad(float x, float y, float width, float height);
    void DropStaleTextures();

    Gpu::Context* context_ = nullptr;
    QOpenGLExtraFunctions* gl_ = nullptr;
    bool tried_ = false;
    bool ready_ = false;
    GLuint program_ = 0;
    GLuint framebuffer_ = 0;
    GLuint target_texture_ = 0;
    QSize target_size_;
    GLint transform_at_ = -1;
    GLint origin_at_ = -1;
    GLint extent_at_ = -1;
    GLint flat_color_at_ = -1;
    GLint use_flat_at_ = -1;
    std::unordered_map<qint64, TileTexture> textures_;   // chave: QImage::cacheKey()
    std::vector<GLuint> spare_textures_;
    uint64_t frame_ = 0;
};

GpuState::~GpuState() {
    if (ready_ && context_ && context_->MakeCurrent()) {
        for (const auto& [key, texture] : textures_) {
            gl_->glDeleteTextures(1, &texture.id);
        }
        if (!spare_textures_.empty()) {
            gl_->glDeleteTextures(static_cast<GLsizei>(spare_textures_.size()), spare_textures_.data());
        }
        gl_->glDeleteTextures(1, &target_texture_);
        gl_->glDeleteFramebuffers(1, &framebuffer_);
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
    gl_->glGenFramebuffers(1, &framebuffer_);
    ready_ = true;
    return true;
}

bool GpuState::EnsureTarget(QSize physical_size) {
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    if (physical_size == target_size_) {
        return true;
    }
    if (target_texture_ == 0) {
        gl_->glGenTextures(1, &target_texture_);
    }
    gl_->glBindTexture(GL_TEXTURE_2D, target_texture_);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, physical_size.width(), physical_size.height(), 0,
                      GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target_texture_, 0);
    if (gl_->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        target_size_ = QSize();
        return false;
    }
    target_size_ = physical_size;
    return true;
}

// Textura do ladrilho, enviada só quando a imagem mudou (a chave do QImage muda a cada escrita).
GLuint GpuState::TextureFor(const QImage& tile_image) {
    TileTexture& texture = textures_[tile_image.cacheKey()];
    texture.last_frame = frame_;
    if (texture.id != 0) {
        return texture.id;
    }
    if (spare_textures_.empty()) {
        gl_->glGenTextures(1, &texture.id);
    } else {
        texture.id = spare_textures_.back();
        spare_textures_.pop_back();
    }
    gl_->glBindTexture(GL_TEXTURE_2D, texture.id);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl_->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, Tile::SIZE, Tile::SIZE, 0, GL_BGRA, GL_UNSIGNED_BYTE,
                      tile_image.constBits());
    gl_->glGenerateMipmap(GL_TEXTURE_2D);
    Gpu::Settings::CountUploadedTiles(Gpu::Front::View, 1);
    return texture.id;
}

bool GpuState::Refuse(const QString& reason) {
    Gpu::Settings::SetViewStatus(Gpu::Backend::Cpu, reason);
    return false;
}

void GpuState::ReportTextureBytes() const {
    const uint64_t tiles = textures_.size() + spare_textures_.size();
    const uint64_t target = static_cast<uint64_t>(target_size_.width()) * target_size_.height() * Gpu::kBytesPerPixel;
    Gpu::Settings::SetTextureBytes(Gpu::Front::View,
                                   tiles * Tile::BYTE_SIZE * kMipNumerator / kMipDenominator + target);
}

void GpuState::DrawQuad(float x, float y, float width, float height) {
    gl_->glUniform2f(origin_at_, x, y);
    gl_->glUniform2f(extent_at_, width, height);
    context_->DrawUnitQuad();
}

void GpuState::DropStaleTextures() {
    for (auto it = textures_.begin(); it != textures_.end();) {
        if (frame_ - it->second.last_frame < kStaleFrames) {
            ++it;
            continue;
        }
        if (spare_textures_.size() < kMaxSpareTextures) {
            spare_textures_.push_back(it->second.id);
        } else {
            gl_->glDeleteTextures(1, &it->second.id);
        }
        it = textures_.erase(it);
    }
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
    // que a placa tem. A conta usa os ladrilhos visíveis que ainda precisam de textura, os que a
    // vista já segura (inclusive os da reserva) e o alvo desta leitura.
    size_t new_tile_textures = 0;
    for (int32_t ty = ty_min; ty <= ty_max; ++ty) {
        for (int32_t tx = tx_min; tx <= tx_max; ++tx) {
            const auto it = tiles.find(MakeTileKey(tx, ty));
            if (it != tiles.end() && textures_.find(it->second.cacheKey()) == textures_.end()) {
                ++new_tile_textures;
            }
        }
    }
    const uint64_t tiles_after =
        textures_.size() + std::max<uint64_t>(spare_textures_.size(), new_tile_textures);
    const uint64_t tile_bytes = static_cast<uint64_t>(Tile::BYTE_SIZE) * kMipNumerator / kMipDenominator;
    const uint64_t target_bytes =
        static_cast<uint64_t>(physical_size.width()) * physical_size.height() * Gpu::kBytesPerPixel;
    const uint64_t view_bytes = tiles_after * tile_bytes + target_bytes;
    const uint64_t stamp_bytes = Gpu::Settings::TextureBytes(Gpu::Front::Stamp);
    const uint64_t budget = context_->MemoryBudgetBytes();
    if (view_bytes + stamp_bytes > budget) {
        context_->DoneCurrent();
        return Refuse(QStringLiteral("vista pede %1 MB e o carimbo segura %2 MB, acima do teto único de %3 MB da placa")
                          .arg(view_bytes / (uint64_t{1} << 20))
                          .arg(stamp_bytes / (uint64_t{1} << 20))
                          .arg(budget / (uint64_t{1} << 20)));
    }
    if (!EnsureTarget(physical_size)) {
        context_->DoneCurrent();
        return Refuse(QStringLiteral("a placa recusou o alvo de desenho"));
    }
    ++frame_;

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
            gl_->glBindTexture(GL_TEXTURE_2D, TextureFor(tile_image));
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
    DropStaleTextures();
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
