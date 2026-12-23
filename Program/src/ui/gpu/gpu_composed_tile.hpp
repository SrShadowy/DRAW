#pragma once

#include "gpu_context.hpp"
#include "gpu_handles.hpp"

#if QT_CONFIG(opengl)

#include <QMatrix4x4>
#include <QPointF>
#include <QRectF>
#include <cstdint>

namespace Draw {

// Um ladrilho composto em resolução nativa e desenhado na janela pelos níveis reduzidos da textura,
// como a vista parada faz (ui/canvas/gpu_tile_textures.cpp), ou sem eles. É um só, refeito a cada ladrilho.
// Toda chamada pede o contexto corrente.
class GpuComposedTile {
public:
    // Cria o programa, a textura e o alvo na primeira vez. false = a placa recusou.
    [[nodiscard]] bool Ensure(Gpu::Context& context);
    // Liga o ladrilho como alvo e devolve a transformação da folha para ele. `corner` é o canto do
    // ladrilho na folha, em pixels.
    [[nodiscard]] QMatrix4x4 BindTarget(QPointF corner);
    // Desenha o ladrilho em `on_sheet` no alvo ligado agora. `reduced_levels`: refaz e usa os níveis
    // reduzidos (a vista pela placa); sem eles, só o filtro bilinear (a vista pelo processador).
    void Draw(const QMatrix4x4& to_window, const QRectF& on_sheet, bool reduced_levels);
    [[nodiscard]] uint64_t TextureBytes() const noexcept;

private:
    Gpu::Context* context_ = nullptr;
    GLuint program_ = 0;
    Gpu::Uniforms uniforms_;
    Gpu::Texture texture_;
    Gpu::Framebuffer target_;
};

} // namespace Draw

#endif // QT_CONFIG(opengl)
