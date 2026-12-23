#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)
#include "gpu_memory_policy.hpp"
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QString>
#include <QSurfaceFormat>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>

namespace Draw::Gpu {

// Um contexto OpenGL de mesa por processo, dono da canalização comum às duas frentes da F64:
// vista do canvas (`ui/canvas/canvas_gpu_state.cpp`) e carimbo da placa (`ui/gpu/`).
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

    // O sistema já decidiu a placa desta sessão? (O contexto foi criado, ou a criação foi tentada.)
    // A escolha de placa das Preferências só vale antes disso (gpu_devices.hpp).
    [[nodiscard]] static bool WasCreated() noexcept;
    // O nome que o driver dá à placa em uso ("" antes de o contexto existir).
    [[nodiscard]] const QString& RendererName() const noexcept { return renderer_name_; }

    // O formato de todo contexto do DRAW (OpenGL de mesa 3.3): os que dividem texturas têm de combinar.
    [[nodiscard]] static QSurfaceFormat Format();
    [[nodiscard]] bool MakeCurrent();
    void DoneCurrent();
    [[nodiscard]] QOpenGLExtraFunctions* Gl() noexcept { return gl_; }
    [[nodiscard]] int MaxTextureSide() const noexcept { return max_texture_side_; }
    // Teto único de memória de vídeo do processo (MemoryBudget, abaixo), que vista e carimbo
    // dividem. Relê a memória livre da placa a cada chamada: outro programa pode ter ocupado ou
    // soltado memória desde a última. Pede o contexto corrente.
    [[nodiscard]] uint64_t MemoryBudgetBytes();
    // Quem guarda memória de vídeo "para depois" (o carimbo, entre traços) registra como devolvê-la.
    // ReclaimIdle chama todos: é o que uma frente faz antes de desistir da placa por falta de
    // espaço. Só na thread da interface.
    static void AddReclaimer(const void* owner, std::function<void()> release);
    static void RemoveReclaimer(const void* owner);
    static void ReclaimIdle();
    // A placa é desta thread? O carimbo recusa o traço quando a chamada vem de outra thread.
    [[nodiscard]] bool OnOwnThread() const noexcept;

    // Programa de `vertex` + `fragment` (0 se não compilar; o motivo vai para o log).
    [[nodiscard]] GLuint BuildProgram(const char* vertex, const std::string& fragment);
    // Textura sem filtro e com borda repetida; `linear` liga o filtro bilinear.
    [[nodiscard]] GLuint MakeTexture(GLenum internal_format, int width, int height, GLenum format, GLenum type,
                                     const void* pixels, bool linear);
    // Alvo de desenho com `first` (e `second`, se não for 0) como saídas 0 e 1. 0 = a placa recusou.
    [[nodiscard]] GLuint MakeTarget(GLuint first, GLuint second = 0);
    // Só para teste: enquanto ligado, MakeTarget recusa, como uma placa sem memória.
    void RefuseTargetsForTest(bool refuse) noexcept { refuse_targets_ = refuse; }
    // Só para teste: a placa como se tivesse no máximo `bytes` para o DRAW (0 = o teto de verdade).
    void LimitMemoryForTest(uint64_t bytes) noexcept { memory_limit_for_test_ = bytes; }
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
    uint64_t total_memory_bytes_ = 0;    // memória dedicada da placa; 0 = o driver não informa
    GLenum free_memory_query_ = 0;       // consulta da memória livre agora; 0 = o driver não informa
    QString renderer_name_;
    bool tried_ = false;
    bool ready_ = false;
    bool refuse_targets_ = false;
    uint64_t memory_limit_for_test_ = 0;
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
