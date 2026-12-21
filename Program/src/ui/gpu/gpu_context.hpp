#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <string>
#include <unordered_map>

namespace Draw::Gpu {

// Um contexto OpenGL de mesa por processo, dono da canalização comum às duas frentes da F64:
// vista do canvas (`ui/canvas/canvas_gpu_state.cpp`) e carimbo da placa (`ui/brush_gpu/`).
// Antes da F64 cada frente criava o seu próprio contexto e repetia compilação de shader, textura,
// alvo de desenho e quad; qualquer correção tinha de ser feita duas vezes.
//
// Uma chamada a MakeCurrent normaliza o estado que as duas frentes compartilham (blend, scissor e
// alinhamento de pixels), para que o que uma deixou ligado não altere a outra. Cada frente continua
// responsável pelo seu próprio programa, texturas e todos os uniformes.
class Context {
public:
    // O contexto do processo, ou nullptr sem QApplication. Vive até o fim da plataforma gráfica.
    [[nodiscard]] static Context* Shared() noexcept;
    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    [[nodiscard]] bool MakeCurrent();
    void DoneCurrent();
    [[nodiscard]] QOpenGLExtraFunctions* Gl() noexcept { return gl_; }
    [[nodiscard]] int MaxTextureSide() const noexcept { return max_texture_side_; }
    // A placa é desta thread? O carimbo recusa o traço quando a chamada vem de outra thread.
    [[nodiscard]] bool OnOwnThread() const noexcept;

    // Programa de `vertex` + `fragment` (0 se não compilar; o motivo vai para o log).
    [[nodiscard]] GLuint BuildProgram(const char* vertex, const std::string& fragment);
    // Textura sem filtro e com borda repetida; `linear` liga o filtro bilinear.
    [[nodiscard]] GLuint MakeTexture(GLenum internal_format, int width, int height, GLenum format, GLenum type,
                                     const void* pixels, bool linear);
    // Alvo de desenho com `first` (e `second`, se não for 0) como saídas 0 e 1. 0 = a placa recusou.
    [[nodiscard]] GLuint MakeTarget(GLuint first, GLuint second = 0);
    void DrawUnitQuad();

private:
    Context() = default;
    [[nodiscard]] bool Initialize();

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

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
