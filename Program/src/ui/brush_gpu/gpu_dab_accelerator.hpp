#pragma once

#include "../../brush/dab_accelerator.hpp"
#include <memory>

namespace Draw {

// F64d (BETA): o carimbo do dedo com patch de mistura (o Óleo Real e parentes) feito pela placa de
// vídeo. Durante o traço a camada riscada mora numa textura do tamanho da folha, enviada ladrilho
// a ladrilho conforme o traço chega neles; a cada passo do motor a caixa riscada volta para os
// ladrilhos (Flush). O motor continua dono do resto: ver brush/dab_accelerator.hpp.
//
// Um por processo (GpuDabAccelerator::Shared), sempre na thread da interface. Recusa o traço, e o
// motor segue no processador, quando: a opção está desligada, não há OpenGL de mesa recente, a folha
// passa do limite de textura da placa ou do teto de memória, ou a chamada vem de outra thread.
class GpuDabAccelerator final : public DabAccelerator {
public:
    GpuDabAccelerator();
    ~GpuDabAccelerator() override;

    // O acelerador do processo, ou nullptr com a opção desligada (preferência do usuário ou a
    // variável de ambiente kForceEnvironmentVariable).
    [[nodiscard]] static GpuDabAccelerator* Shared();
    static void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] static bool IsEnabled() noexcept;
    static constexpr const char* kForceEnvironmentVariable = "DRAW_GPU_STAMP";

    [[nodiscard]] bool BeginStroke(const BrushParams& params, const Canvas& canvas, SparseGrid& grid) override;
    void AbsorbMixPatch(const MixPatchAbsorb& absorb) override;
    void Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) override;
    void Flush() override;
    void EndStroke() override;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace Draw
