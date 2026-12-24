#pragma once

#include "gpu_context.hpp"
#include "gpu_handles.hpp"
#include "../../render/layer_sandwich.hpp"

#if QT_CONFIG(opengl)

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Draw {

// A pilha da camada residente quando ela não é só Normal (gpu_stack_shader.hpp): o programa e, por
// ladrilho riscado, as texturas do que não muda durante o traço — as camadas de baixo, a cobertura
// da camada (máscara), a base do recorte dela e cada passo de cima. Toda chamada pede o contexto corrente.
class GpuStackTiles {
public:
    [[nodiscard]] bool Begin(Gpu::Context& context, const Canvas& canvas, const LayerSandwich& sandwich);
    void Clear() { tiles_.clear(); }

    // Programa ligado e uniformes que valem para todos os ladrilhos. Os de lugar (transform, origin,
    // extent...) são os mesmos do programa simples: quem chama os escreve por Places().
    void Use(const Canvas& canvas, const LayerSandwich& sandwich);
    [[nodiscard]] GLuint Program() const noexcept { return program_; }
    [[nodiscard]] Gpu::Uniforms& Places() noexcept { return uniforms_; }
    // Liga as texturas do ladrilho, compondo-as na primeira vez.
    void Bind(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty);

    [[nodiscard]] uint64_t TextureBytes() const noexcept;
    // O que as texturas ocupam se o traço passar por todos os ladrilhos da folha.
    [[nodiscard]] static uint64_t WorstCaseBytes(const Canvas& canvas, const LayerSandwich& sandwich) noexcept;

private:
    struct Parts {
        Gpu::Texture below;
        Gpu::Texture cover;
        Gpu::Texture clip_base;
        std::array<Gpu::Texture, kMaxSandwichSteps> steps;
    };
    [[nodiscard]] Parts& PartsOf(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty);
    void BindOne(int unit, const Gpu::Texture& texture);
    [[nodiscard]] GLuint Upload(bool has_content);

    Gpu::Context* context_ = nullptr;
    GLuint program_ = 0;
    bool program_tried_ = false;
    Gpu::Uniforms uniforms_;
    GLint has_below_at_ = -1;
    GLint has_clip_base_at_ = -1;
    std::array<GLint, kMaxSandwichSteps> has_step_at_{};
    LayerFilter below_filter_;
    std::vector<LayerFilter> step_filters_;
    std::unordered_map<uint64_t, Parts> tiles_;
    std::vector<TileRef> scratch_refs_;
    std::vector<Color32> scratch_pixels_;
    std::vector<uint8_t> scratch_cover_;
};

} // namespace Draw

#endif // QT_CONFIG(opengl)
