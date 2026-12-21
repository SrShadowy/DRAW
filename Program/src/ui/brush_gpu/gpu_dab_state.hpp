#pragma once

#include "gpu_dab_accelerator.hpp"
#include "gpu_stroke_view.hpp"
#include "../gpu/gpu_context.hpp"

#if QT_CONFIG(opengl)
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// O que o acelerador guarda na placa durante um traço (camada, patch, caixa do carimbo, máscaras)
// e como cria, envia e solta cada coisa. Separado de gpu_dab_accelerator.cpp (teto G5).

namespace Draw {

inline constexpr int64_t kBytesPerMegabyte = int64_t{1} << 20;
inline constexpr int kBytesPerPixel = 4;
inline constexpr int kChannelMax = 255;
// Teto da memória de vídeo do traço (camada + caixa do carimbo + patch): acima disso o traço fica
// no processador. A folha 9999×9999 com o pincel de 5000 px pede ~0,9 GB.
inline constexpr int64_t kMaxStrokeBytes = int64_t{1536} << 20;
inline constexpr int kPatchBytesPerCell = 2 * 2 * 4 * 4;   // duas texturas de 4 floats, em dupla (ida e volta)
// Folga, em pixels, em volta da caixa do maior carimbo (ponta girada cobre a diagonal).
inline constexpr double kTipDiagonal = 1.41421356;
// Abaixo disto a cópia de volta aos ladrilhos não compensa abrir a região paralela.
inline constexpr int kParallelCopyMinTiles = 128;
inline constexpr int kBoxSlackPx = 4;

inline uint64_t TileKey(int32_t tx, int32_t ty) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 32) | static_cast<uint32_t>(ty);
}

struct GpuDabBox {
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = 0;   // exclusivo
    int32_t y1 = 0;
    [[nodiscard]] bool Empty() const noexcept { return x1 <= x0 || y1 <= y0; }
    [[nodiscard]] int32_t Width() const noexcept { return x1 - x0; }
    [[nodiscard]] int32_t Height() const noexcept { return y1 - y0; }
    void Include(const GpuDabBox& other) noexcept {
        if (other.Empty()) return;
        if (Empty()) { *this = other; return; }
        x0 = std::min(x0, other.x0);
        y0 = std::min(y0, other.y0);
        x1 = std::max(x1, other.x1);
        y1 = std::max(y1, other.y1);
    }
};

struct GpuDabAccelerator::State {
    Gpu::Context* context = nullptr;
    QOpenGLExtraFunctions* gl = nullptr;
    GLuint absorb_program = 0;
    GLuint deposit_program = 0;
    Gpu::Uniforms absorb;
    Gpu::Uniforms deposit;
    bool programs_tried = false;

    SparseGrid* grid = nullptr;
    int32_t sheet_w = 0;
    int32_t sheet_h = 0;
    GLuint layer = 0;
    GLuint layer_target = 0;
    int32_t layer_w = 0;
    int32_t layer_h = 0;
    std::unordered_set<uint64_t> uploaded;   // ladrilhos da camada já na placa neste traço

    GLuint patch_lo[2] = {0, 0};
    GLuint patch_hi[2] = {0, 0};
    GLuint patch_target[2] = {0, 0};
    int32_t patch_cells = 0;
    int32_t patch_step = 1;
    int32_t patch_x0 = 0;
    int32_t patch_y0 = 0;
    int current = 0;

    GLuint box_copy = 0;
    GLuint box_target = 0;
    int32_t box_side = 0;

    std::unordered_map<const BrushTip*, GLuint> masks;   // pontas e texturas deste traço
    GpuDabBox pending;                                         // o que a placa pintou e os ladrilhos ainda não têm
    std::unordered_map<uint64_t, TileWorkItem> touched;
    std::vector<uint8_t> readback;
    // Camada residente: pedida para o próximo traço, e valendo no traço em andamento.
    const Layer* resident_layer = nullptr;
    bool resident = false;
    GpuStrokeView stroke_view;
    std::vector<const TileWorkItem*> copy_list;          // os ladrilhos de uma volta, para a cópia em paralelo

    [[nodiscard]] bool EnsurePrograms();
    [[nodiscard]] bool EnsureLayer();
    [[nodiscard]] bool EnsurePatch(int32_t extent);
    [[nodiscard]] bool EnsureBoxCopy(int32_t side);
    void UploadTiles(const GpuDabBox& box);
    // Memória de vídeo que o carimbo segura agora: camada, caixa do carimbo e patch.
    void ReportTextureBytes() const;
    [[nodiscard]] GLuint MaskTexture(const BrushTip& mask);
    void SetMixSpace(Gpu::Uniforms& uniforms, ColorMixMode mode);
    void DropPatch();
    void DropMasks();
};

} // namespace Draw

#endif // QT_CONFIG(opengl)
