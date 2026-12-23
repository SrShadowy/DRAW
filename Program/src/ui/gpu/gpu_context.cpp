#include "gpu_context.hpp"
#include "gpu_status.hpp"

#if QT_CONFIG(opengl)
#include "../../core/base/logger.hpp"
#include <QCoreApplication>
#include <QSurfaceFormat>
#include <QThread>
#include <algorithm>
#include <utility>
#include <vector>
#include <cstring>

namespace Draw::Gpu {

namespace {

constexpr int kGlMajor = 3;
constexpr int kGlMinor = 3;
constexpr int kLogBytes = 512;
constexpr GLenum kNumExtensions = 0x821D;
constexpr GLenum kExtensions = 0x1F03;
constexpr GLenum kGpuMemoryDedicatedNvx = 0x9047;
constexpr GLenum kGpuMemoryAvailableNowNvx = 0x9049;
constexpr GLenum kTextureFreeMemoryAti = 0x87FC;
bool creation_tried = false;   // a placa desta sessão já foi decidida pelo sistema

bool HasExtension(QOpenGLExtraFunctions* gl, const char* wanted) {
    GLint count = 0;
    gl->glGetIntegerv(kNumExtensions, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* name = reinterpret_cast<const char*>(gl->glGetStringi(kExtensions, static_cast<GLuint>(i)));
        if (name && std::strcmp(name, wanted) == 0) {
            return true;
        }
    }
    return false;
}

// Um valor em KB que o driver informa por glGetIntegerv; 0 se não vier nada.
uint64_t QueryKilobytes(QOpenGLExtraFunctions* gl, GLenum what) {
    GLint kilobytes[4] = {};   // a consulta da ATI devolve quatro valores; o primeiro é o total livre
    gl->glGetIntegerv(what, kilobytes);
    return kilobytes[0] > 0 ? static_cast<uint64_t>(kilobytes[0]) * kBytesPerKilobyte : uint64_t{};
}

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

bool Context::WasCreated() noexcept { return creation_tried; }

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

namespace {

std::vector<std::pair<const void*, std::function<void()>>>& Reclaimers() {
    static std::vector<std::pair<const void*, std::function<void()>>> reclaimers;
    return reclaimers;
}

} // namespace

void Context::AddReclaimer(const void* owner, std::function<void()> release) {
    Reclaimers().emplace_back(owner, std::move(release));
}

void Context::RemoveReclaimer(const void* owner) {
    std::erase_if(Reclaimers(), [owner](const auto& entry) { return entry.first == owner; });
}

void Context::ReclaimIdle() {
    for (const auto& [owner, release] : Reclaimers()) {
        release();
    }
}

uint64_t Context::MemoryBudgetBytes() {
    if (memory_limit_for_test_ != 0) {
        return memory_limit_for_test_;
    }
    std::optional<uint64_t> free_now;
    if (free_memory_query_ != 0) {
        free_now = QueryKilobytes(gl_, free_memory_query_);
    }
    return MemoryBudget(total_memory_bytes_, free_now, Settings::MostTextureBytesHeld());
}

bool Context::OnOwnThread() const noexcept {
    return QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
}

QSurfaceFormat Context::Format() {
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(kGlMajor, kGlMinor);
    format.setProfile(QSurfaceFormat::CoreProfile);
    return format;
}

bool Context::Initialize() {
    if (tried_) {
        return ready_;
    }
    tried_ = true;
    creation_tried = true;
    const QSurfaceFormat format = Format();
    // F64b: com a superfície pedida ao abrir, as texturas daqui e as da janela são as mesmas.
    context_.setShareContext(QOpenGLContext::globalShareContext());
    context_.setFormat(format);
    surface_.setFormat(format);
    surface_.create();
    if (!surface_.isValid() || !context_.create() || context_.isOpenGLES() || !context_.makeCurrent(&surface_)) {
        return false;
    }
    gl_ = context_.extraFunctions();
    gl_->glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_side_);
    // Memória dedicada e a consulta da memória livre: NVX quando há (AMD e NVIDIA no Mesa e no
    // driver da NVIDIA); senão só a memória livre da ATI, sem total.
    if (HasExtension(gl_, "GL_NVX_gpu_memory_info")) {
        total_memory_bytes_ = QueryKilobytes(gl_, kGpuMemoryDedicatedNvx);
        free_memory_query_ = kGpuMemoryAvailableNowNvx;
    } else if (HasExtension(gl_, "GL_ATI_meminfo")) {
        free_memory_query_ = kTextureFreeMemoryAti;
        total_memory_bytes_ = QueryKilobytes(gl_, kTextureFreeMemoryAti);   // o livre no nascimento faz de total
    }
    const uint64_t free_now = free_memory_query_ != 0 ? QueryKilobytes(gl_, free_memory_query_) : uint64_t{};
    LOG_INFO("GPU", "Memória de vídeo: {} MB na placa, {} MB livres agora, teto de {} MB",
             total_memory_bytes_ / kBytesPerMegabyte, free_now / kBytesPerMegabyte,
             MemoryBudgetBytes() / kBytesPerMegabyte);
    renderer_name_ = QString::fromUtf8(reinterpret_cast<const char*>(gl_->glGetString(GL_RENDERER)));
    LOG_INFO("GPU", "Contexto criado em: {}", renderer_name_.toStdString());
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
    if (refuse_targets_ || gl_->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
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
