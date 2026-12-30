#pragma once

#include "../../brush/dab_accelerator.hpp"
#include "gpu_status.hpp"
#include "../../core/canvas/view_state.hpp"
#include <QRect>
#include <QSize>
#include <memory>

class QPainter;

namespace Draw {

class Layer;
namespace Gpu {
struct SurfaceTarget;
}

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
    static constexpr const char* kForceEnvironmentVariable = Gpu::kStampEnvironmentVariable;

    [[nodiscard]] bool BeginStroke(const BrushParams& params, const Canvas& canvas, const Selection& selection,
                                   SparseGrid& grid) override;
    void AbsorbMixPatch(const MixPatchAbsorb& absorb) override;
    void Stamp(const DabContext& ctx, const std::vector<TileWorkItem>& work) override;
    [[nodiscard]] Color32 ReadPixel(int32_t x, int32_t y) override;
    void Flush() override;
    void EndStroke() override;
    [[nodiscard]] bool DefersTileWriteback() const noexcept override;

    // Camada residente (docs/GPU.md, "Camada residente"): o próximo traço, se aceito, mantém a camada só na placa
    // e a tela lê dela; os ladrilhos recebem os pixels no fim do traço. `layer` é a camada que vai
    // ser riscada; nullptr = traço comum (os ladrilhos voltam a cada passo). Quem começa o traço
    // decide antes de BeginStroke, com GpuStrokeView::WhyNot.
    void PrepareResident(const Layer* layer) noexcept;
    // O traço em andamento está residente?
    [[nodiscard]] bool IsResident() const noexcept;
    // A volta dos pixels sem parar a janela, depois do último carimbo do traço residente
    // (CanvasStrokeLanding). LandStep dá um passo e devolve quantos ladrilhos ainda faltam.
    [[nodiscard]] size_t TilesAway() const noexcept;
    [[nodiscard]] bool IsTileHome(int32_t tx, int32_t ty) const noexcept;
    size_t LandStep();
    // Cria o contexto e compila os programas da placa agora, em vez de no 1º traço (o driver leva
    // centenas de ms na primeira vez). Repetir não custa nada.
    void WarmUp();
    // Pinta por cima do conteúdo de sempre os ladrilhos em que a placa está à frente da memória.
    // Devolve a memória de vídeo guardada para o próximo traço (a camada, a cópia de trecho, a
    // máscara da seleção). Não faz nada no meio de um traço. Chamado sozinho depois de um tempo
    // sem pintar e por quem precisar do espaço (Gpu::Context::ReclaimIdle).
    void ReleaseIdleMemory();
    void PaintResidentOver(QPainter& painter, const Canvas& canvas, const ViewState& view, QSize logical_size,
                           const QRect& screen_rect);
    // F64b: o mesmo, direto na superfície da janela.
    void PaintResidentOnSurface(const Gpu::SurfaceTarget& surface, const Canvas& canvas, const ViewState& view,
                                QSize logical_size, double device_pixel_ratio, const QRect& screen_rect);
    [[nodiscard]] DabFeatures Capabilities() const noexcept override;
    [[nodiscard]] StrokeAssessment AssessStroke(const BrushParams& params, const Canvas& canvas, const Layer& layer,
                                                bool paints_mask, DabFeatures context) const override;
    void StrokeDeclined(DabFeatures missing, std::string_view reason) override;

private:
    [[nodiscard]] static bool Refuse(const QString& reason);
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace Draw
