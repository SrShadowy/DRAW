#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

namespace Draw::Gpu {

// Dono automático de uma textura OpenGL: solta o nome no destrutor e no Reset, e não deixa copiar
// (só mover). O dono de contexto (GpuState, LayerSession, GpuDabAccelerator::State) pode continuar
// com os seus Drop…, mas eles só pedem Reset; um caminho de saída novo não vaza mais a textura.
class Texture {
public:
    Texture() = default;
    Texture(QOpenGLExtraFunctions* gl, GLuint id) noexcept { Reset(gl, id); }
    ~Texture() { Reset(); }

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&& other) noexcept : gl_(other.gl_), owner_(other.owner_), id_(other.id_) {
        other.gl_ = nullptr;
        other.owner_ = nullptr;
        other.id_ = 0;
    }
    Texture& operator=(Texture&& other) noexcept {
        if (this != &other) {
            Reset();
            gl_ = other.gl_;
            owner_ = other.owner_;
            id_ = other.id_;
            other.gl_ = nullptr;
            other.owner_ = nullptr;
            other.id_ = 0;
        }
        return *this;
    }

    [[nodiscard]] GLuint Id() const noexcept { return id_; }
    [[nodiscard]] explicit operator bool() const noexcept { return id_ != 0; }

    void Reset(QOpenGLExtraFunctions* gl, GLuint id) noexcept {
        Reset();
        if (id != 0) {
            gl_ = gl;
            owner_ = QOpenGLContext::currentContext();
            id_ = id;
        }
    }
    void Reset() noexcept {
        if (id_ != 0 && gl_ != nullptr && owner_ != nullptr && QOpenGLContext::currentContext() == owner_) {
            gl_->glDeleteTextures(1, &id_);
        }
        gl_ = nullptr;
        owner_ = nullptr;
        id_ = 0;
    }

private:
    QOpenGLExtraFunctions* gl_ = nullptr;
    QOpenGLContext* owner_ = nullptr;
    GLuint id_ = 0;
};

// Dono automático de um alvo de desenho (FBO), nas mesmas regras da textura.
class Framebuffer {
public:
    Framebuffer() = default;
    Framebuffer(QOpenGLExtraFunctions* gl, GLuint id) noexcept { Reset(gl, id); }
    ~Framebuffer() { Reset(); }

    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;
    Framebuffer(Framebuffer&& other) noexcept : gl_(other.gl_), owner_(other.owner_), id_(other.id_) {
        other.gl_ = nullptr;
        other.owner_ = nullptr;
        other.id_ = 0;
    }
    Framebuffer& operator=(Framebuffer&& other) noexcept {
        if (this != &other) {
            Reset();
            gl_ = other.gl_;
            owner_ = other.owner_;
            id_ = other.id_;
            other.gl_ = nullptr;
            other.owner_ = nullptr;
            other.id_ = 0;
        }
        return *this;
    }

    [[nodiscard]] GLuint Id() const noexcept { return id_; }
    [[nodiscard]] explicit operator bool() const noexcept { return id_ != 0; }

    void Reset(QOpenGLExtraFunctions* gl, GLuint id) noexcept {
        Reset();
        if (id != 0) {
            gl_ = gl;
            owner_ = QOpenGLContext::currentContext();
            id_ = id;
        }
    }
    void Reset() noexcept {
        if (id_ != 0 && gl_ != nullptr && owner_ != nullptr && QOpenGLContext::currentContext() == owner_) {
            gl_->glDeleteFramebuffers(1, &id_);
        }
        gl_ = nullptr;
        owner_ = nullptr;
        id_ = 0;
    }

private:
    QOpenGLExtraFunctions* gl_ = nullptr;
    QOpenGLContext* owner_ = nullptr;
    GLuint id_ = 0;
};

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
