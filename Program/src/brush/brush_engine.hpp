#pragma once

#include "brush_params.hpp"
#include "brush_tip.hpp"
#include "brush_dab_variation.hpp"
#include "smudge_source.hpp"
#include "stroke_point.hpp"
#include "stabilizer.hpp"
#include "interpolator.hpp"
#include "brush_tile_stamper.hpp"
#include "dab_capabilities.hpp"
#include "../core/canvas/canvas.hpp"
#include <unordered_map>
#include <chrono>
#include <deque>
#include <functional>

namespace Draw {

class DabAccelerator;

// Orquestrador de Pintura e Execução de Traços
class BrushEngine {
public:
    BrushEngine() noexcept;
    ~BrushEngine() noexcept = default;

    // Configuração do Pincel e Cor Ativa
    void SetParams(const BrushParams& params) noexcept;
    // O pincel como foi configurado. Com a cor transparente o traço apaga (StrokePaintMode), mas
    // quem lê os parâmetros (painel, preset, gravação, coop) continua vendo o pincel escolhido.
    [[nodiscard]] const BrushParams& Params() const noexcept { return set_params_; }

    void SetActiveColor(Color32 color) noexcept;
    [[nodiscard]] Color32 ActiveColor() const noexcept { return active_color_; }

    void SetStabilizerLevel(int level) noexcept { 
        stabilizer_.SetLevel(static_cast<Draw::StabilizerLevel>(level)); 
    }
    [[nodiscard]] int StabilizerLevel() const noexcept { 
        return static_cast<int>(stabilizer_.Level()); 
    }

    // Camada alvo explicita (Draw Coop: o Host aplica o traco de outro participante na camada
    // DELE, sem mexer na camada ativa de ninguem). kActiveLayerTarget = camada ativa (padrao).
    static constexpr int kActiveLayerTarget = -1;
    void SetTargetLayerId(int layer_id) noexcept { target_layer_id_ = layer_id; }
    [[nodiscard]] int TargetLayerId() const noexcept { return target_layer_id_; }

    // Ciclo de Vida do Traço
    void BeginStroke(Canvas& canvas, const StrokePoint& initial_pt);
    void UpdateStroke(Canvas& canvas, const StrokePoint& raw_pt);
    bool StepCatchUp(Canvas& canvas);
    void EndStroke(Canvas& canvas);
    // Solta os carimbos que o fim do traço ainda deve (o que o estabilizador segura e a ponta), sem
    // fechar o traço. EndStroke faz isto sozinho; separado, serve a quem precisa de tempo entre o
    // último carimbo e o fechamento (a volta dos pixels da placa). Repetir não carimba de novo.
    void FinishStrokePath(Canvas& canvas);
    // O mesmo fim, um carimbo por chamada (true = carimbou), para quem precisa devolver a vez no meio.
    bool StepStrokePath(Canvas& canvas);

    [[nodiscard]] bool IsInStroke() const noexcept { return is_in_stroke_; }
    [[nodiscard]] size_t StrokeDabCount() const noexcept { return stroke_dab_count_; }
    [[nodiscard]] bool HasPendingCatchUp() const noexcept { return stabilizer_.HasPendingDistance(); }
    // Retângulo do canvas (x1/y1 exclusivos) que os carimbos do último passo tocaram: a união de
    // LastDirtyTileRects(), não os ladrilhos inteiros. Fora dele nada mudou neste passo.
    [[nodiscard]] const RectI& LastDirtyRect() const noexcept { return last_dirty_rect_; }
    [[nodiscard]] const std::vector<std::pair<int32_t, int32_t>>& LastDirtyTiles() const noexcept { return last_dirty_tiles_; }
    // Mesmo índice de LastDirtyTiles(): o retângulo do canvas (x1/y1 exclusivos) que os carimbos do
    // último passo tocaram em cada ladrilho. Fora dele o ladrilho não mudou neste passo.
    [[nodiscard]] const std::vector<RectI>& LastDirtyTileRects() const noexcept { return last_dirty_tile_rects_; }
    [[nodiscard]] const std::unordered_map<uint64_t, TilePtr>& StrokeOldTiles() const noexcept { return stroke_old_tiles_; }
    void ClearStrokeOldTiles() noexcept { stroke_old_tiles_.clear(); }
    // F21h: ladrilhos de umidade antes do traço (o desfazer adota, como StrokeOldTiles).
    [[nodiscard]] const std::unordered_map<uint64_t, TilePtr>& StrokeOldWetTiles() const noexcept {
        return stroke_old_wet_tiles_;
    }
    void ClearStrokeOldWetTiles() noexcept { stroke_old_wet_tiles_.clear(); }
    // F21h, convidado do coop: umidade e relógio vêm só do Host (Commit/CommitTile). O traço lê a
    // umidade para pegar tinta, mas não grava o plano nem anda o relógio (a prévia não os desfaz).
    void SetWetStateFromHost(bool on) noexcept { wet_from_host_ = on; }
    [[nodiscard]] bool WetStateFromHost() const noexcept { return wet_from_host_; }
    // F25: o traço escreve na máscara da camada alvo (Layer::MaskGrid) em vez dos pixels. Pintar
    // soma alfa (esconde), a borracha tira (devolve). Sem tinta molhada nem trava de transparência.
    // Desligado (o padrão), nada muda no motor.
    void SetPaintsMask(bool on) noexcept { paints_mask_ = on; }
    [[nodiscard]] bool PaintsMask() const noexcept { return paints_mask_; }
    // Carimbo pronto: chamado depois de cada carimbo pintado dentro de um passo do traço, com
    // LastDirtyTiles() e LastDirtyTileRects() já contando com ele. Existe para a tela mostrar o que
    // um passo demorado já pintou. Quem observa só lê: não chama o motor de volta nem altera o
    // documento. Vazio (o padrão), nada muda.
    void SetStampObserver(std::function<void()> observer) { stamp_observer_ = std::move(observer); }
    // F64d (BETA): quem carimba no lugar do processador, ou nullptr (o de sempre). Vale a partir do
    // próximo traço; cada traço pergunta ao acelerador se ele o aceita (ver dab_accelerator.hpp).
    // `context`: o que só quem começa o traço sabe e o acelerador precisa aceitar (simetria, sala;
    // conjunto de DabFeature, ver dab_capabilities.hpp).
    void SetDabAccelerator(DabAccelerator* accelerator, DabFeatures context = 0) noexcept {
        accelerator_ = accelerator;
        accelerator_context_ = context;
    }
    // O traço em andamento está indo pelo acelerador?
    [[nodiscard]] bool IsStrokeAccelerated() const noexcept { return accelerated_; }
    // O acelerador está adiando os ladrilhos da camada alvo (camada residente na placa)? Enquanto
    // for verdade, leituras de ladrilhos no MEIO do traço veem o estado de antes do traço: chame
    // FlushAcceleratedPixels() antes. A composição dos ladrilhos sujos e a tela consultam isto;
    // é a única pergunta que diz se os ladrilhos estão atrasados.
    [[nodiscard]] bool TilesDeferred() const noexcept;
    // Põe os ladrilhos em dia, agora, com o que o acelerador já carimbou. O motor chama no fim do
    // traço; quem precisar LER os ladrilhos da camada riscada antes disso chama primeiro.
    void FlushAcceleratedPixels();
    // Fim de um passo para o acelerador: o motor só deixa o acelerador adiar a escrita quando
    // TilesDeferred() é verdadeiro. A tela que repinta NO MEIO de um passo (traço pesado) chama
    // antes de recompor.
    void EndAcceleratedStep();
private:
    std::function<void()> stamp_observer_;
    [[nodiscard]] Layer* ResolveTargetLayer(Canvas& canvas) const noexcept;
    // A mesma, ou nullptr se ela não aceita tinta: oculta, travada (ela ou uma pasta acima) ou sem pixels.
    [[nodiscard]] Layer* PaintableTarget(Canvas& canvas) const noexcept;
    // A grade em que o traço escreve: os pixels da camada, ou a máscara dela (F25).
    [[nodiscard]] SparseGrid& TargetGrid(Layer& layer) const noexcept {
        return paints_mask_ ? layer.MaskGrid() : layer.Grid();
    }
    bool paints_mask_ = false;
    // F65: a área do traço (já cruzada com a seleção), calculada uma vez no começo dele. Sem ela, vale a
    // seleção do canvas.
    void BeginStrokeArea(const Canvas& canvas, const Layer* target, Vec2 start);
    [[nodiscard]] const Selection& StrokeSelection(const Canvas& canvas) const noexcept {
        return stroke_has_area_ ? stroke_area_ : canvas.GetSelection();
    }
    Selection stroke_area_;
    bool stroke_has_area_ = false;

    // set_params_ é o que SetParams recebeu; params_ é o que o traço usa: igual, salvo o modo, que
    // vira borracha enquanto a cor ativa é transparente.
    BrushParams set_params_;
    BrushParams params_;
    int target_layer_id_ = kActiveLayerTarget;
    Color32 active_color_{0, 0, 0, 255};
    // Bloco 4: cor sorteada uma vez no começo do traço (variação de cor por traço). Sem essa
    // variação, BaseColor() é a cor ativa, lida na hora (o de antes).
    Color32 stroke_color_{0, 0, 0, 255};
    [[nodiscard]] Color32 BaseColor() const noexcept;
    // Bloco 4 (brush_engine_color.cpp): sorteia a cor do traço; cor do carimbo; tinta do carimbo.
    void BeginStrokeColor(const StrokePoint& initial_pt);
    // `base_override`: cor de uma cerda (F21g) no lugar da cor ativa, já com a variação de matiz.
    [[nodiscard]] Color32 DabColor(const DabVariation& variation,
                                   const Color32* base_override = nullptr) const noexcept;
    // `force_color`: as cerdas já carregaram a própria cor; o carimbo pinta com ela.
    void ApplyDabInk(DabContext& ctx, const DabVariation& variation, Color32 dab_color,
                     bool force_color) const noexcept;
    Color32 picked_ink_color_{0, 0, 0, 255}; // Tinta atual retida na ponta do pincel
    double ink_r_ = 0.0;
    double ink_g_ = 0.0;
    double ink_b_ = 0.0;

    Stabilizer stabilizer_;
    StrokeInterpolator interpolator_;

    bool is_in_stroke_ = false;
    bool path_finished_ = false;   // o fim do traço já foi todo gerado; falta só o que está em closing_dabs_
    std::deque<StrokePoint> closing_dabs_;
    [[nodiscard]] bool StampClosingDab(Canvas& canvas);
    RectI last_dirty_rect_;
    std::vector<std::pair<int32_t, int32_t>> last_dirty_tiles_;
    std::vector<RectI> last_dirty_tile_rects_;
    std::unordered_map<uint64_t, TilePtr> stroke_old_tiles_;
    std::unordered_map<uint64_t, TilePtr> stroke_old_wet_tiles_;
    // F21h: como pegar tinta pela umidade, fixo durante o traço (camada e relógio não mudam);
    // inativo sem tinta molhada ou com dry_pickup = 1 (a pega não depende da umidade: nem lê o
    // plano). DepositWet grava a umidade de um carimbo já pintado, com o relógio do começo do traço.
    WetPickup stroke_wet_;
    bool stroke_deposits_wet_ = false;
    uint32_t stroke_wet_clock_ = 0;
    bool wet_from_host_ = false;
    void DepositWet(Canvas& canvas, const DabContext& ctx, const std::vector<TileWorkItem>& work);
    // Reaproveitado entre dabs: evita uma alocação no heap por dab (só cresce, nunca encolhe).
    std::vector<TileWorkItem> dab_work_list_;

    Vec2 last_dab_pos_{0, 0};
    bool has_last_dab_pos_ = false;
    SmudgeAccumulator smudge_accum_;   // patch de tinta do dedo (Smudge)
    SmudgeMixPatch smudge_mix_patch_;  // dedo com mistura perceptual/pigmento ou tinta própria
    DabAccelerator* accelerator_ = nullptr;
    DabFeatures accelerator_context_ = 0;   // contexto do traço (simetria, sala...)
    bool accelerated_ = false;              // este traço vai pelo acelerador
    bool accelerated_patch_ready_ = false;  // o patch do acelerador já absorveu um carimbo
    // brush_engine_stamp.cpp: zera os patches e pergunta ao acelerador se ele aceita o traço; no fim
    // do traço, solta os dois. StampPaint é a conta por pixel de um carimbo, por quem estiver no comando.
    void BeginStrokePatches(Canvas& canvas);
    void EndStrokePatches();
    [[nodiscard]] std::vector<std::pair<int32_t, int32_t>> StampPaint(const DabContext& ctx,
                                                                      std::vector<TileWorkItem>& work);
    // F21g: estado por cerda (cor retida e carga), preservado durante o traço. Vetor vazio = sem cerdas.
    struct BristleState {
        double r = 0.0;
        double g = 0.0;
        double b = 0.0;
        double load = 1.0;
    };
    std::vector<BristleState> bristles_;
    DabRng dab_rng_;                   // F17: semeado pelo 1º ponto de cada traço
    // Bloco 5 (brush_engine_sensors.cpp): estado das entradas dos sensores neste traço.
    DabRng sensor_rng_;
    StrokePoint sensor_prev_;
    bool sensor_has_prev_ = false;
    double sensor_distance_ = 0;
    double sensor_speed_ = 0;
    double sensor_direction_ = 0;
    SensorFactors sensor_factors_;
    void BeginStrokeSensors(const StrokePoint& initial_pt);
    void StepSensors(const StrokePoint& dab);
    [[nodiscard]] DabVariation Sensed(DabVariation variation) const noexcept;
    std::vector<Vec2> sketch_points_;  // F18: pontos do traço já percorridos (modo Sketch)
    // F18: grade espacial dos pontos (célula ≈ raio máximo): cada passo só testa as células vizinhas.
    std::unordered_map<uint64_t, std::vector<uint32_t>> sketch_cells_;
    std::vector<uint32_t> sketch_candidates_;   // reaproveitado entre passos
    double sketch_cell_px_ = 0;
    // F19 — airbrush: carimbos devidos pelo tempo de evento, e onde a ponta está agora.
    StrokePoint airbrush_point_;
    bool has_airbrush_point_ = false;
    double airbrush_debt_ = 0;
    double last_event_ms_ = 0;

    // Fita: vértice anterior do caminho, comprimento já percorrido e a maior cobertura de cada pixel
    // neste traço (por tile). Compor sempre a partir do pixel de antes do traço (stroke_old_tiles_)
    // com a cobertura máxima faz as dobras não escurecerem e o traço ao vivo sair igual ao de uma vez.
    bool ribbon_has_last_ = false;
    bool ribbon_first_segment_ = true;
    Vec2 ribbon_last_pos_{0, 0};
    Vec2 ribbon_last_dir_{0, 0};
    double ribbon_last_width_ = 0;
    double ribbon_arc_ = 0;
    std::unordered_map<uint64_t, std::vector<uint8_t>> ribbon_coverage_;

    std::chrono::steady_clock::time_point stroke_start_time_;
    // Tempo gasto dentro do motor neste traço (BeginStroke, UpdateStroke e EndStroke): o resto da
    // duração do traço é a mão de quem pinta e a tela.
    double stroke_paint_ms_ = 0;
    size_t stroke_dab_count_ = 0;

    // Um passo do traço: um carimbo, ou N sorteados quando há variação (F17)
    void StampDab(Canvas& canvas, const StrokePoint& dab);
    void StampVaried(Canvas& canvas, const StrokePoint& dab);
    // F19 (brush_engine_sketch.cpp): carimbos do airbrush pelo tempo de evento da caneta
    void AirbrushTick(Canvas& canvas, double event_ms);
    // F18 (brush_engine_sketch.cpp): ligações do modo Sketch, desenhadas com carimbos finos
    void SketchStep(Canvas& canvas, const StrokePoint& dab);
    void CollectSketchCandidates(Vec2 center, double radius);
    void AddSketchPoint(Vec2 point);
    void StampLine(Canvas& canvas, Vec2 from, Vec2 to, double width, double pressure);
    // Bloco 7 (brush_engine_ribbon.cpp): a fita — um segmento do caminho por passo do traço.
    void RibbonStep(Canvas& canvas, const StrokePoint& dab);
    void ResetRibbon() noexcept;
    // Marca tiles e retângulo sujos do passo (o mesmo acúmulo dos carimbos).
    void NoteDirty(const std::vector<std::pair<int32_t, int32_t>>& tiles, const RectI& bounds);
    // Executa um carimbo (dab) circular ou de ponta customizada no canvas
    struct DabInkOverride {
        Color32 color;
    };
    void StampOne(Canvas& canvas, const StrokePoint& dab, const DabVariation& variation,
                  const DabInkOverride* ink_override = nullptr);
    // Contorno do traço: marca a cobertura do carimbo atual e estampa a borda FORA dela, antes da
    // tinta. `paint_work`/`paint_bounds` vêm do PrepareDab; devolve os ladrilhos/retilho tocados.
    void StampBorder(Canvas& canvas, const DabContext& ctx,
                     const std::vector<TileWorkItem>& paint_work,
                     std::vector<std::pair<int32_t, int32_t>>& out_tiles, RectI& out_bounds);
    // Cobertura do traço até aqui (alfa por pixel): a borda nunca pisa a tinta já dada.
    SparseGrid stroke_border_coverage_;
    std::vector<TileWorkItem> border_work_list_;
    // A parte do StampOne que não pinta: estado do traço, contexto e ladrilhos do carimbo (com a
    // captura para o desfazer). false = nada a pintar (camada travada, fora da tela).
    bool PrepareDab(Canvas& canvas, const StrokePoint& dab, const DabVariation& variation,
                    const DabInkOverride* ink_override, DabContext& ctx, RectI& bounds,
                    std::vector<TileWorkItem>& work);
    // F21g (brush_engine_bristles.cpp): um passo vira N sub-carimbos; primeiro atualiza a cor/carga
    // de todas as cerdas na tela de antes, depois carimba (a ordem não muda o resultado).
    void StampBristles(Canvas& canvas, const StrokePoint& dab);
    void UpdateBristleInk(Canvas& canvas, const SparseGrid& grid, Vec2 pos, Color32 active,
                          size_t index);
    // Smudge (brush_engine_smudge.cpp) e F21f (pincel que carrega tinta): o patch absorve o que
    // está sob a ponta antes do carimbo. Devolve true se o carimbo usa o patch de mistura
    // (pigmento/perceptual, tinta própria, mistura na ponta ou carry_ink) em vez do acumulador do
    // dedo normal.
    bool AbsorbInkPatch(const Canvas& canvas, const SparseGrid& grid, Vec2 pos, double radius,
                        double smudge_fraction, bool is_smudge, Color32 dab_color);
    // Smudge: divide um passo longo em sub-dabs (evita faixas).
    void StampSmudgeSubsteps(Canvas& canvas, const StrokePoint& dab, double step, double max_step);
};

} // namespace Draw
