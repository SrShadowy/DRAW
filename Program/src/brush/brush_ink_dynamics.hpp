#pragma once

#include "brush_tile_stamper.hpp"
#include "../core/canvas/canvas.hpp"
#include "../core/effects/wet_paint.hpp"
#include <unordered_map>
#include <vector>

namespace Draw {

// Estado contínuo de carregamento e mistura da tinta na ponta durante um traço.
struct InkState {
    Color32 active_color;
    Color32 picked_ink_color;
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

// Amostra a cor subjacente no início do traço para Smudge, Brush e WaterColor. `wet` (F21h): a
// tinta de baixo pesa pela umidade dela (inativo = como antes).
void InitializeStrokeInk(const Canvas& canvas,
                         const Layer* layer,
                         const BrushParams& params,
                         Vec2 start_pos,
                         InkState& ink,
                         const WetPickup& wet = {});

// Atualiza o carregamento contínuo da ponta durante um dab de Brush ou WaterColor. `allow_dry`
// (F21g) também deixa o Color pegar tinta do canvas quando `carry_ink` está ligado.
void UpdateDabInkDynamics(const Canvas& canvas,
                          const SparseGrid& grid,
                          const BrushParams& params,
                          Vec2 dab_pos,
                          InkState& ink,
                          double& in_out_dab_alpha,
                          bool allow_dry = false,
                          const WetPickup& wet = {},
                          const Color32* sampled_override = nullptr);
// `sampled_override`: a cor sob a ponta, quando quem chama a tem de uma fonte mais atual que
// `grid` (o traço pela placa de vídeo, em que os ladrilhos podem estar atrasados).

// Prepara a lista de TileWorkItem dentro da área delimitada pelo dab e captura snapshots de undo.
// Ladrilho vazio em que o carimbo não pode mudar nada fica de fora (sem alocar nem guardar para o
// desfazer): sempre na borracha; no desfoque, quando os quatro vizinhos também estão vazios (ele
// não escreve em pixel transparente, mas um vizinho com conteúdo lê este ladrilho na borda); e no
// dedo, quando `deposits_nothing` diz que o patch dele não carrega tinta nenhuma.
// `tiles_behind`: a tinta deste traço está na placa e a memória dos ladrilhos já tocados (os que estão em
// `stroke_old_tiles`) é a de antes. Eles contam como cheios, sem olhar: a memória não sabe responder, e
// varrê-la inteira a cada carimbo era o que travava o pincel gigante em folha vazia.
void CollectDabTileWorkItems(const BrushParams& params,
                             SparseGrid& grid,
                             Vec2 dab_pos,
                             double r_outer2,
                             double r_inner2,
                             const RectI& pixel_bounds,
                             std::unordered_map<uint64_t, TilePtr>& stroke_old_tiles,
                             std::vector<TileWorkItem>& out_work_list,
                             bool deposits_nothing = false,
                             bool tiles_behind = false);

// Soma os ladrilhos alterados por um carimbo (e o trecho de cada um) ao sujo do passo.
void AccumulateDirtyTiles(const std::vector<std::pair<int32_t, int32_t>>& modified_tiles,
                          const RectI& dab_bounds,
                          std::vector<std::pair<int32_t, int32_t>>& last_dirty_tiles,
                          std::vector<RectI>& last_dirty_tile_rects,
                          RectI& last_dirty_rect);

} // namespace Draw
