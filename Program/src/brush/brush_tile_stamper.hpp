#pragma once

#include "../core/base/types.hpp"
#include "../core/tiles/tile.hpp"
#include "../core/tiles/sparse_grid.hpp"
#include "../core/selection/selection.hpp"
#include "brush_params.hpp"
#include "smudge_source.hpp"
#include "smudge_mix.hpp"
#include "stroke_point.hpp"
#include <array>
#include <vector>
#include <utility>

namespace Draw {

struct TileWorkItem {
    Tile* tile = nullptr;
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t start_x = 0;
    int32_t end_x = 0;
    int32_t start_y = 0;
    int32_t end_y = 0;
    int32_t tile_left = 0;
    int32_t tile_top = 0;
    bool fully_inside = false;
    bool is_full_tile = false;
    bool was_empty = false;
};

inline constexpr double kNotPaintingMask = -1;
inline constexpr double kMaskHideNothing = 0;

struct DabContext {
    Vec2 pos;
    double radius = 0.0;
    double r_outer = 0.0;
    double r_outer2 = 0.0;
    double r_inner2 = 0.0;
    double fade_range = 0.0;
    double dab_alpha = 0.0;
    double texture_strength = 0;   // F19: força da textura neste carimbo (já com a pressão)
    // Bloco 2: origem da textura somada ao pixel do canvas (deslocamento, e −centro do carimbo quando
    // a textura é por carimbo). 0 = presa ao canvas (o de antes).
    int32_t texture_dx = 0;
    int32_t texture_dy = 0;
    double cos_ang = 1.0;
    double sin_ang = 0.0;
    double inv_radius = 1.0;
    double inv_roundness = 1.0;
    Color32 active_color;
    Color32 picked_ink_color;
    double ink_r = 0.0;
    double ink_g = 0.0;
    double ink_b = 0.0;
    uint32_t dab_index = 0;
    bool lock_alpha = false;
    // F25: pintando na máscara, quanto a cor do pincel esconde (0 = branco, 255 = preto); o carimbo
    // leva o alfa da máscara em direção a esse valor. kNotPaintingMask = traço normal.
    double mask_hide_target = kNotPaintingMask;
    const Selection* selection = nullptr;
    const BrushParams* params = nullptr;
    SparseGrid* grid = nullptr;
    int32_t canvas_width = 0;
    int32_t canvas_height = 0;
    // Patch de tinta do dedo; aponta para membro do BrushEngine, valido durante o StampBatch.
    const SmudgeAccumulator* smudge_accum = nullptr;
    // Preenchido no lugar de smudge_accum quando o dedo mistura fora do sRGB ou tem tinta própria.
    const SmudgeMixPatch* smudge_mix = nullptr;
    static constexpr int kLutSize = 8192;
    const float* falloff_lut = nullptr;
    double lut_scale = 0.0;
};

// Carimbos de mistura (perceptual/pigmento) custam várias vezes o Normal por pixel, e um carimbo
// grande cabe em 1–4 tiles de 256 px: dividir o lote por tile deixa threads paradas ou desequilibradas.
// Esses carimbos cortam TODOS os tiles do lote em faixas de linhas (StampMixBatch) e repartem as faixas
// numa região paralela só por carimbo. Devolve 1 (serial) para área pequena (em pixels) ou dentro de
// outra região paralela. Cada pixel é independente, então o resultado não depende da divisão.
[[nodiscard]] int MixStampThreads(int64_t pixels) noexcept;   // smudge_mix.cpp
// Linhas por faixa entregue a cada thread: as linhas do círculo têm larguras diferentes.
inline constexpr int kMixStampRowChunk = 8;

using DabFalloffLut = std::array<float, DabContext::kLutSize + 1>;
// Monta a tabela de queda radial quando compensa (ponta redonda grande) e a aponta em ctx.
// F25: quanto uma cor esconde quando pintada na máscara (255 − luminância: preto esconde tudo,
// branco nada) e se este carimbo pinta a máscara por esse valor (borracha, dedo e desfoque não).
[[nodiscard]] double MaskHideForColor(Color32 color) noexcept;
[[nodiscard]] bool PaintsMaskValue(const DabContext& ctx) noexcept;
[[nodiscard]] bool WantsDabFalloffLut(const DabContext& ctx) noexcept;
void PrepareDabFalloffLut(DabContext& ctx, DabFalloffLut& lut) noexcept;
// Miolo do carimbo do modo Cor num ladrilho inteiro que já tem conteúdo (brush_tile_stamper_interior.cpp).
// Devolve true se algum pixel mudou.
[[nodiscard]] bool StampFullInteriorBlended(const DabContext& ctx, const TileWorkItem& work, Color32* tile_data);
// Threads para um lote de `total_tiles` unidades; abaixo de kMinParallelWorkTiles o lote é serial.
[[nodiscard]] int StampWorkerThreads(int total_tiles) noexcept;
inline constexpr int kMinParallelWorkTiles = 4;

// Executor modular de estampagem de ladrilhos com especialização por modo (ROADMAP F2/F3)
class BrushTileStamper {
public:
    static std::vector<std::pair<int32_t, int32_t>> StampBatch(
        const DabContext& ctx, std::vector<TileWorkItem>& work_list);

    // Vários carimbos de um mesmo passo (cerdas, F21g) numa região paralela só: a unidade é o
    // ladrilho e, dentro dele, os carimbos seguem a ordem do vetor, então cada pixel vê a mesma
    // sequência do carimbo-a-carimbo (bit a bit igual). Devolve os ladrilhos alterados de cada carimbo.
    // Só para CanStampOrdered (sem desfoque, dedo ou mistura, que têm lote próprio).
    static std::vector<std::vector<std::pair<int32_t, int32_t>>> StampOrderedBatch(
        std::vector<DabContext>& ctxs, std::vector<std::vector<TileWorkItem>>& work_lists);   // brush_tile_stamper_ordered.cpp
    [[nodiscard]] static bool CanStampOrdered(const BrushParams& params) noexcept;
    // Um ladrilho de um carimbo, pelo modo do pincel (Normal; a mistura passa pelo StampMixBatch).
    static bool StampTileByMode(const DabContext& ctx, TileWorkItem& work);

    static bool StampTile_Color(const DabContext& ctx, TileWorkItem& work);
    static bool StampTile_BinaryPen(const DabContext& ctx, TileWorkItem& work);
    static bool StampTile_Eraser(const DabContext& ctx, TileWorkItem& work);
    static bool StampTile_Marker(const DabContext& ctx, TileWorkItem& work);
    // F25: pintar na máscara pelo valor da cor (brush_tile_stamper_mask.cpp).
    static bool StampTile_MaskValue(const DabContext& ctx, TileWorkItem& work);
    static bool StampTile_Blur(const DabContext& ctx, TileWorkItem& work);
    static bool StampTile_Smudge(const DabContext& ctx, TileWorkItem& work);
    // Os dois carimbos de mistura pintam a faixa de linhas de `work` e NÃO marcam o tile: quem marca é
    // o StampMixBatch, uma vez por tile, depois que todas as faixas terminam.
    static bool StampTile_ColorMix(const DabContext& ctx, TileWorkItem& work);    // brush_tile_stamper_mix.cpp
    static bool StampTile_SmudgeMix(const DabContext& ctx, TileWorkItem& work);   // smudge_mix.cpp
    // `ink_mix`: pincel com mistura (StampTile_ColorMix); senão, o dedo com mistura (StampTile_SmudgeMix).
    static std::vector<std::pair<int32_t, int32_t>> StampMixBatch(
        const DabContext& ctx, std::vector<TileWorkItem>& work_list, bool ink_mix);   // brush_tile_stamper_mix.cpp
};

} // namespace Draw
