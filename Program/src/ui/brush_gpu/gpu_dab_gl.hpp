#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <string>
#include <unordered_map>

namespace Draw::GpuDab {

// Contexto próprio do carimbo pela placa (OpenGL de mesa recente, sem janela) e as miudezas de GL que o
// acelerador repete: programa com uniformes por nome, textura e alvo de desenho.
class GlHost {
public:
    // Cria o contexto na primeira chamada; depois só o torna corrente. false = sem OpenGL que sirva
    // (a resposta fica guardada: não tenta de novo).
    [[nodiscard]] bool MakeCurrent();
    [[nodiscard]] QOpenGLExtraFunctions* Gl() noexcept { return gl_; }
    [[nodiscard]] int MaxTextureSide() const noexcept { return max_texture_side_; }
    // O contexto é desta thread?
    [[nodiscard]] bool OnOwnThread() const;

    // Programa de `vertex` + `fragment` (0 se não compilar; o motivo vai para o log).
    [[nodiscard]] GLuint BuildProgram(const char* vertex, const std::string& fragment);
    // Textura sem filtro e com borda repetida; `linear` liga o filtro bilinear.
    [[nodiscard]] GLuint MakeTexture(GLenum internal_format, int width, int height, GLenum format, GLenum type,
                                     const void* pixels, bool linear);
    // Alvo de desenho com `first` (e `second`, se não for 0) como saídas 0 e 1. 0 = a placa recusou.
    [[nodiscard]] GLuint MakeTarget(GLuint first, GLuint second);
    void DrawUnitQuad();

private:
    QOffscreenSurface surface_;
    QOpenGLContext context_;
    QOpenGLExtraFunctions* gl_ = nullptr;
    GLuint quad_array_ = 0;
    GLuint quad_buffer_ = 0;
    int max_texture_side_ = 0;
    bool tried_ = false;
    bool ready_ = false;
};

// Uniformes de um programa pelo nome, com a posição guardada depois da primeira consulta.
class Uniforms {
public:
    Uniforms() = default;
    Uniforms(QOpenGLExtraFunctions* gl, GLuint program) : gl_(gl), program_(program) {}
    [[nodiscard]] GLint At(const char* name);

private:
    QOpenGLExtraFunctions* gl_ = nullptr;
    GLuint program_ = 0;
    std::unordered_map<std::string, GLint> locations_;
};

} // namespace Draw::GpuDab

#endif // QT_CONFIG(opengl)
