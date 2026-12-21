#include "gpu_context.hpp"

#if QT_CONFIG(opengl)
#include "../../core/base/logger.hpp"
#include <QCoreApplication>
#include <QSurfaceFormat>
#include <QThread>

namespace Draw::Gpu {

namespace {

constexpr int kGlMajor = 3;
constexpr int kGlMinor = 3;
constexpr int kLogBytes = 512;

GLuint Compile(QOpenGLExtraFunctions* gl, GLenum type, const char* source) {
    const GLuint shader = gl->glCreateShader(type);
    gl->glShaderSource(shader, 1, &source, nullptr);
    gl->glCompileShader(shader);
    GLint compiled = GL_FALSE;
    gl->glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) {
        return shader;
    }
    char log[kLogBytes] = {};
    gl->glGetShaderInfoLog(shader, kLogBytes, nullptr, log);
    LOG_WARN("GPU", "Programa não compilou: {}", log);
    gl->glDeleteShader(shader);
    return 0;
}

} // namespace

Context* Context::Shared() noexcept {
    // O contexto não pode sobreviver à plataforma gráfica; sai junto com o QCoreApplication.
    static Context* shared = nullptr;
    if (!QCoreApplication::instance()) {
        return nullptr;
    }
    if (!shared) {
        shared = new Context();
        qAddPostRoutine([]() {
            delete shared;
            shared = nullptr;
        });
    }
    return shared;
}

Context::~Context() {
    if (ready_ && context_.makeCurrent(&surface_)) {
        gl_->glDeleteBuffers(1, &quad_buffer_);
        gl_->glDeleteVertexArrays(1, &quad_array_);
        context_.doneCurrent();
    }
}

bool Context::OnOwnThread() const noexcept {
    return QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
}

bool Context::Initialize() {
    if (tried_) {
        return ready_;
    }
    tried_ = true;
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(kGlMajor, kGlMinor);
    format.setProfile(QSurfaceFormat::CoreProfile);
    context_.setFormat(format);
    surface_.setFormat(format);
    surface_.create();
    if (!surface_.isValid() || !context_.create() || context_.isOpenGLES() || !context_.makeCurrent(&surface_)) {
        return false;
    }
    gl_ = context_.extraFunctions();
    gl_->glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_side_);
    static const float kCorners[] = {0, 0, 1, 0, 0, 1, 1, 1};
    gl_->glGenVertexArrays(1, &quad_array_);
    gl_->glBindVertexArray(quad_array_);
    gl_->glGenBuffers(1, &quad_buffer_);
    gl_->glBindBuffer(GL_ARRAY_BUFFER, quad_buffer_);
    gl_->glBufferData(GL_ARRAY_BUFFER, sizeof(kCorners), kCorners, GL_STATIC_DRAW);
    gl_->glEnableVertexAttribArray(0);
    gl_->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    ready_ = true;
    return true;
}

bool Context::MakeCurrent() {
    if (!Initialize()) {
        return false;
    }
    if (QOpenGLContext::currentContext() != &context_ && !context_.makeCurrent(&surface_)) {
        return false;
    }
    // A vista e o carimbo dividem este contexto: o que um deixou ligado não pode alterar o outro.
    gl_->glDisable(GL_BLEND);
    gl_->glDisable(GL_SCISSOR_TEST);
    gl_->glPixelStorei(GL_PACK_ALIGNMENT, 1);
    gl_->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    return true;
}

void Context::DoneCurrent() {
    context_.doneCurrent();
}

GLuint Context::BuildProgram(const char* vertex, const std::string& fragment) {
    const GLuint vertex_shader = Compile(gl_, GL_VERTEX_SHADER, vertex);
    const GLuint fragment_shader = Compile(gl_, GL_FRAGMENT_SHADER, fragment.c_str());
    if (vertex_shader == 0 || fragment_shader == 0) {
        return 0;
    }
    const GLuint program = gl_->glCreateProgram();
    gl_->glAttachShader(program, vertex_shader);
    gl_->glAttachShader(program, fragment_shader);
    gl_->glLinkProgram(program);
    gl_->glDeleteShader(vertex_shader);
    gl_->glDeleteShader(fragment_shader);
    GLint linked = GL_FALSE;
    gl_->glGetProgramiv(program, GL_LINK_STATUS, &linked);
    return linked == GL_TRUE ? program : 0;
}

GLuint Context::MakeTexture(GLenum internal_format, int width, int height, GLenum format, GLenum type,
                            const void* pixels, bool linear) {
    GLuint texture = 0;
    const GLint filter = linear ? GL_LINEAR : GL_NEAREST;
    gl_->glGenTextures(1, &texture);
    gl_->glBindTexture(GL_TEXTURE_2D, texture);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl_->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl_->glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internal_format), width, height, 0, format, type, pixels);
    return texture;
}

GLuint Context::MakeTarget(GLuint first, GLuint second) {
    GLuint target = 0;
    gl_->glGenFramebuffers(1, &target);
    gl_->glBindFramebuffer(GL_FRAMEBUFFER, target);
    gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, first, 0);
    if (second != 0) {
        gl_->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, second, 0);
        const GLenum outputs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        gl_->glDrawBuffers(2, outputs);
    }
    if (gl_->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        gl_->glDeleteFramebuffers(1, &target);
        return 0;
    }
    return target;
}

void Context::DrawUnitQuad() {
    gl_->glBindVertexArray(quad_array_);
    gl_->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

GLint Uniforms::At(const char* name) {
    const auto found = locations_.find(name);
    if (found != locations_.end()) {
        return found->second;
    }
    const GLint location = gl_->glGetUniformLocation(program_, name);
    locations_.emplace(name, location);
    return location;
}

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
