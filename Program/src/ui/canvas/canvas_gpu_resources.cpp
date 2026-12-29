// CanvasGpuState: cria, prende e conta o que fica na placa (programa, alvo de leitura e superfície). O
// desenho do quadro está em canvas_gpu_state.cpp.
#include "canvas_gpu_resources.hpp"
#include "../gpu/gpu_status.hpp"
#include "../../core/tiles/tile.hpp"

#if QT_CONFIG(opengl)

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

} // namespace

CanvasGpuState::~CanvasGpuState() {
    if (ready_ && context_ && context_->MakeCurrent()) {
        tiles_.DropAll();
        target_texture_.Reset();
        framebuffer_.Reset();
        surface_framebuffer_.Reset();
        gl_->glDeleteProgram(program_);
        context_->DoneCurrent();
    }
}

bool CanvasGpuState::EnsureReady() {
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

bool CanvasGpuState::EnsureTarget(QSize physical_size) {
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

bool CanvasGpuState::BindSurface(const Gpu::SurfaceTarget& surface) {
    if (!surface_framebuffer_) {
        GLuint framebuffer = 0;
        gl_->glGenFramebuffers(1, &framebuffer);
        surface_framebuffer_.Reset(gl_, framebuffer);
    }
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, surface_framebuffer_.Id());
    if (surface.generation == surface_generation_) {
        return true;
    }
    gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, surface.texture, 0);
    const bool complete = gl_->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    surface_generation_ = complete ? surface.generation : uint64_t{};
    surface_size_ = complete ? surface.size : QSize();
    if (target_texture_) {
        // A vista não volta mais para a memória: o alvo de leitura não precisa ficar na placa.
        target_texture_.Reset();
        target_size_ = QSize();
    }
    return complete;
}

void CanvasGpuState::ReportTextureBytes() const {
    const auto bytes_of = [](QSize size) {
        return static_cast<uint64_t>(size.width()) * static_cast<uint64_t>(size.height()) * Gpu::kBytesPerPixel;
    };
    const uint64_t targets = (target_size_.isValid() ? bytes_of(target_size_) : 0) +
                             (surface_size_.isValid() ? bytes_of(surface_size_) : 0);
    Gpu::Settings::SetTextureBytes(Gpu::Front::View, tiles_.Bytes() + targets);
}

} // namespace Draw

#endif // QT_CONFIG(opengl)
