#include "canvas_gpu_state.hpp"
#include "canvas_overlay_renderer.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/tiles/tile.hpp"
#include "../../render/tile_projection_cache.hpp"

#include <QCoreApplication>
#include <QTransform>

#if QT_CONFIG(opengl)
#include <QMatrix4x4>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <algorithm>
#include <vector>

namespace Draw {

namespace {

constexpr int kGlMajor = 3;
constexpr int kGlMinor = 3;
// Teto de ladrilhos na placa: 1024 × 256 KB = 256 MB (341 MB com os níveis reduzidos). Uma vista
// com mais ladrilhos visíveis que isso fica no caminho de sempre.
constexpr size_t kMaxGpuTiles = 1024;
// Textura sem uso por este tanto de quadros volta para a reserva.
constexpr uint64_t kStaleFrames = 120;
constexpr size_t kMaxSpareTextures = 64;
constexpr float kChannelMax = 255;
constexpr int kBytesPerPixel = 4;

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
    [[nodiscard]] bool BuildProgram();
    [[nodiscard]] GLuint CompileShader(GLenum type, const char* source);
    [[nodiscard]] bool EnsureTarget(QSize physical_size);
    [[nodiscard]] GLuint TextureFor(const QImage& tile_image);
    void DrawQuad(float x, float y, float width, float height);
    void DropStaleTextures();

    QOffscreenSurface surface_;
    QOpenGLContext context_;
    QOpenGLExtraFunctions* gl_ = nullptr;
    bool tried_ = false;
    bool ready_ = false;
    GLuint program_ = 0;
    GLuint vertex_array_ = 0;
    GLuint vertex_buffer_ = 0;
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
    if (ready_ && context_.makeCurrent(&surface_)) {
        for (const auto& [key, texture] : textures_) {
            gl_->glDeleteTextures(1, &texture.id);
        }
        if (!spare_textures_.empty()) {
            gl_->glDeleteTextures(static_cast<GLsizei>(spare_textures_.size()), spare_textures_.data());
        }
        gl_->glDeleteTextures(1, &target_texture_);
        gl_->glDeleteFramebuffers(1, &framebuffer_);
        gl_->glDeleteBuffers(1, &vertex_buffer_);
        gl_->glDeleteVertexArrays(1, &vertex_array_);
        gl_->glDeleteProgram(program_);
        context_.doneCurrent();
    }
}

bool GpuState::EnsureReady() {
    if (tried_) {
        return ready_ && context_.makeCurrent(&surface_);
    }
    tried_ = true;
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(kGlMajor, kGlMinor);
    format.setProfile(QSurfaceFormat::CoreProfile);
    context_.setFormat(format);
    surface_.setFormat(format);
    surface_.create();
    if (!surface_.isValid() || !context_.create() || context_.isOpenGLES() ||
        !context_.makeCurrent(&surface_)) {
        return false;
    }
    gl_ = context_.extraFunctions();
    if (!BuildProgram()) {
        context_.doneCurrent();
        return false;
    }
    static const float kCorners[] = {0, 0, 1, 0, 0, 1, 1, 1};
    gl_->glGenVertexArrays(1, &vertex_array_);
    gl_->glBindVertexArray(vertex_array_);
    gl_->glGenBuffers(1, &vertex_buffer_);
    gl_->glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
    gl_->glBufferData(GL_ARRAY_BUFFER, sizeof(kCorners), kCorners, GL_STATIC_DRAW);
    gl_->glEnableVertexAttribArray(0);
    gl_->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    gl_->glGenFramebuffers(1, &framebuffer_);
    ready_ = true;
    return true;
}

GLuint GpuState::CompileShader(GLenum type, const char* source) {
    const GLuint shader = gl_->glCreateShader(type);
    gl_->glShaderSource(shader, 1, &source, nullptr);
    gl_->glCompileShader(shader);
    GLint compiled = GL_FALSE;
    gl_->glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        gl_->glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool GpuState::BuildProgram() {
    const GLuint vertex = CompileShader(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader);
    if (vertex == 0 || fragment == 0) {
        return false;
    }
    program_ = gl_->glCreateProgram();
    gl_->glAttachShader(program_, vertex);
    gl_->glAttachShader(program_, fragment);
    gl_->glLinkProgram(program_);
    gl_->glDeleteShader(vertex);
    gl_->glDeleteShader(fragment);
    GLint linked = GL_FALSE;
    gl_->glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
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
    return texture.id;
}

void GpuState::DrawQuad(float x, float y, float width, float height) {
    gl_->glUniform2f(origin_at_, x, y);
    gl_->glUniform2f(extent_at_, width, height);
    gl_->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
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
        image.bytesPerLine() != image.width() * kBytesPerPixel) {
        return false;
    }
    int32_t tx_min = 0;
    int32_t tx_max = 0;
    int32_t ty_min = 0;
    int32_t ty_max = 0;
    CanvasOverlayRenderer::GetVisibleTileBounds(view, QSizeF(logical_size), canvas.Width(), canvas.Height(),
                                                tx_min, tx_max, ty_min, ty_max);
    const size_t visible_tiles = static_cast<size_t>(tx_max - tx_min + 1) * static_cast<size_t>(ty_max - ty_min + 1);
    if (visible_tiles > kMaxGpuTiles || !EnsureReady()) {
        return false;
    }
    if (!EnsureTarget(physical_size)) {
        context_.doneCurrent();
        return false;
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
    gl_->glBindVertexArray(vertex_array_);
    gl_->glUniformMatrix4fv(transform_at_, 1, GL_FALSE, transform.constData());
    gl_->glActiveTexture(GL_TEXTURE0);

    const Color32 paper = canvas.PaperColor();
    gl_->glUniform1i(use_flat_at_, 1);
    gl_->glUniform4f(flat_color_at_, paper.r / kChannelMax, paper.g / kChannelMax, paper.b / kChannelMax, 1);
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
        gl_->glPixelStorei(GL_PACK_ALIGNMENT, kBytesPerPixel);
        gl_->glReadPixels(read_origin.x(), read_origin.y(), image.width(), image.height(), GL_BGRA,
                          GL_UNSIGNED_BYTE, image.bits());
    }
    gl_->glDisable(GL_SCISSOR_TEST);
    DropStaleTextures();
    context_.doneCurrent();
    return drew_all;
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
