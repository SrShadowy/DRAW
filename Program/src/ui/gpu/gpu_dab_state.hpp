#pragma once

#include "gpu_dab_accelerator.hpp"
#include "gpu_handles.hpp"
#include "gpu_layer_session.hpp"
#include "gpu_selection_mask.hpp"
#include "gpu_work_queue.hpp"

#if QT_CONFIG(opengl)
#include <QTimer>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// O que o acelerador do carimbo guarda na placa durante um traço, além da sessão de camada, e como
// cria e solta cada coisa. Separado de gpu_dab_accelerator.cpp (teto G5).

namespace Draw {

inline constexpr int kPatchBytesPerCell = 2 * 2 * 4 * 4;   // duas texturas de 4 floats, em dupla (ida e volta)
// Folga, em pixels, em volta da caixa do maior carimbo (ponta girada cobre a diagonal).
inline constexpr double kTipDiagonal = 1.41421356;
inline constexpr int kBoxSlackPx = 4;

// O que é do carimbo: os programas, o patch de tinta e as máscaras da ponta e da textura. A camada
// na placa, o envio dos ladrilhos, a volta dos pixels e a tela durante o traço são da sessão.
struct GpuDabAccelerator::State {
    struct Program {
        GLuint id = 0;
        Gpu::Uniforms uniforms;
    };
    // Uma família de carimbo = um arquivo de shader e um programa próprio (uma chave a menos).
    enum class Family : uint8_t { None, SmudgePlain, SmudgeMix, Blur, PaintInk, PaintMarker };

    Gpu::LayerSession session;
    Gpu::WorkQueue queue;   // quanto trabalho deste traço a placa ainda deve
    Program absorb_mix;
    Program absorb_plain;
    Program deposit_smudge_mix;
    Program deposit_smudge_plain;
    Program deposit_blur;
    Program deposit_paint_ink;
    Program deposit_paint_marker;
    bool programs_tried = false;

    Gpu::Texture patch_lo[2];
    Gpu::Texture patch_hi[2];
    Gpu::Framebuffer patch_target[2];
    int32_t patch_cells = 0;
    int32_t patch_step = 1;
    int32_t patch_x0 = 0;
    int32_t patch_y0 = 0;
    int current = 0;

    // Mistura dentro da ponta: a soma da tinta sob o carimbo, reduzida em níveis até 1×1 (o último).
    struct TipSumLevel {
        Gpu::Texture lo;
        Gpu::Texture hi;
        Gpu::Framebuffer target;
        int32_t side = 0;
    };
    GLuint tip_sum_program = 0;
    Gpu::Uniforms tip_sum_uniforms;
    std::vector<TipSumLevel> tip_sum;
    // Quanto cada célula do patch ainda tem de ir para a média da ponta. O patch guarda a tinta de
    // ANTES do puxão; quem o lê (o depósito e a próxima absorção) aplica o puxão na leitura.
    float tip_pull = 0;

    Gpu::SelectionMask selection;
    QTimer idle_timer;   // dispara ReleaseIdleMemory depois de um tempo sem pintar
    std::unordered_map<const BrushTip*, Gpu::Texture> masks;   // pontas e texturas deste traço
    // Camada residente pedida para o próximo traço (quem começa o traço decide; ver PrepareResident).
    const Layer* resident_layer = nullptr;

    [[nodiscard]] bool EnsurePrograms();
    [[nodiscard]] bool EnsureTipSumProgram();
    [[nodiscard]] bool EnsurePatch(int32_t extent);
    // Tudo que o traço vai pedir à placa, criado antes do primeiro carimbo: um carimbo recusado no
    // meio seria tinta que some. false = o traço inteiro fica no processador.
    [[nodiscard]] bool ReserveStroke(const BrushParams& params, int64_t box_side);
    // Qual família/programa pinta o carimbo deste pincel (gpu_dab_state.cpp).
    [[nodiscard]] static Family FamilyOf(const BrushParams& params) noexcept;
    // Recusa de combinação que a lista de recursos não expressa (modo de pintura sem mistura).
    [[nodiscard]] static const char* PaintComboReason(const BrushParams& params) noexcept;
    // gpu_dab_paint.cpp: a tinta do carimbo de um modo de pintura e o alfa máximo do marcador.
    void SetPaintInk(Gpu::Uniforms& uniforms, const DabContext& ctx, bool marker);
    // gpu_dab_tip_mix.cpp
    [[nodiscard]] bool EnsureTipSum();
    void DropTipSum();
    // Soma, no último nível, a tinta do patch atual dentro do círculo do carimbo.
    void SumTipInk(Vec2 center, double radius);
    // Liga a soma e o puxão pendente ao programa que vai ler o patch (duas unidades de textura).
    void BindTipMean(Gpu::Uniforms& uniforms, int first_unit);
    // Memória de vídeo que o carimbo segura agora: a sessão (camada, cópia de trecho, vista) e o patch.
    void ReportTextureBytes() const;
    [[nodiscard]] GLuint MaskTexture(const BrushTip& mask);
    void SetMixSpace(Gpu::Uniforms& uniforms, ColorMixMode mode);
    void DropPatch();
    void DropMasks();
};

} // namespace Draw

#else

namespace Draw {
struct GpuDabAccelerator::State {};   // sem OpenGL neste Qt: nenhum traço é aceito
} // namespace Draw

#endif // QT_CONFIG(opengl)
