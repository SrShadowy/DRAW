#pragma once

// O que a vista pela placa segura entre um quadro e outro. Só canvas_gpu_state.cpp (que desenha) e
// canvas_gpu_resources.cpp (que cria e conta) usam.

#include "canvas_gpu_view.hpp"
#include "gpu_tile_textures.hpp"
#include "../gpu/gpu_surface_target.hpp"

#if QT_CONFIG(opengl)
#include "../gpu/gpu_context.hpp"
#include "../gpu/gpu_handles.hpp"

#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTransform>
#include <cstdint>

namespace Draw {

// Para onde a vista vai: uma imagem na memória (a placa desenha num alvo próprio e o trecho volta) ou
// a superfície da janela.
struct GpuViewDestination {
    QImage* image = nullptr;
    const Gpu::SurfaceTarget* surface = nullptr;
    QSize physical_size;   // a vista inteira
    QRect region;          // o trecho desenhado, com a linha 0 em cima
};

// Programa e texturas da vista, um só para o processo (as janelas de canvas dividem).
class CanvasGpuState {
public:
    CanvasGpuState() = default;
    ~CanvasGpuState();
    CanvasGpuState(const CanvasGpuState&) = delete;
    CanvasGpuState& operator=(const CanvasGpuState&) = delete;

    [[nodiscard]] bool Render(const GpuViewDestination& to, const CanvasGpuView::TileCache& tiles, const Canvas& canvas,
                              const ViewState& view, QSize logical_size, const QTransform& sheet_to_window);

private:
    [[nodiscard]] bool EnsureReady();
    [[nodiscard]] bool EnsureTarget(QSize physical_size);
    [[nodiscard]] bool BindSurface(const Gpu::SurfaceTarget& surface);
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
    Gpu::Framebuffer surface_framebuffer_;
    uint64_t surface_generation_ = 0;   // a superfície que está presa ao quadro acima
    QSize surface_size_;
    GLint transform_at_ = -1;
    GLint origin_at_ = -1;
    GLint extent_at_ = -1;
    GLint flat_color_at_ = -1;
    GLint use_flat_at_ = -1;
    GpuTileTextures tiles_;
};

} // namespace Draw

#endif // QT_CONFIG(opengl)
