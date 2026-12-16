#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include "../io/user_settings_bucket_io.hpp"
#include "bucket_fill_mask.hpp"
#include <unordered_map>
#include <cstdint>
#include <vector>

namespace Draw {

// Balde (F23). Detecta a região conectada parecida com o ponto clicado — na camada ativa, em todas as
// visíveis ou nas de referência (F23c), opcionalmente fechando vãos (F23d) —, aplica expandir/contrair
// e borda suave e pinta SÓ na camada ativa. Respeita seleção, camada bloqueada e transparência
// bloqueada (pixel transparente não é tocado; nos demais só a cor muda). Opções no padrão = o mesmo
// resultado de antes das opções. A varinha (F23f) usa a mesma detecção (DetectRegion).
class BucketTool {
public:
    // `out_region` (opcional, F23e): a região pintada, para o gesto de arrastar não repintar a mesma área.
    static RectI Fill(Canvas& canvas, int32_t start_x, int32_t start_y,
                      Color32 fill_color, const BucketSettings& options,
                      std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr,
                      FillMask* out_region = nullptr);

    // F23e — laço: pinta, numa escrita só, cada área (detectada como no clique) que cabe INTEIRA dentro
    // do polígono `lasso` (pontos do canvas) e cuja cor é parecida (tolerância) com a do primeiro ponto
    // do laço — começando no fundo, pinta os espaços e pula as linhas. Áreas que saem do laço ficam de
    // fora. Expandir, borda suave, origem, seleção e bloqueios valem. Fechar vãos só com
    // `lasso_close_gaps` ("Fechar formas abertas"): uma forma com abertura menor que o vão conta como
    // fechada e entra no laço.
    static RectI FillLasso(Canvas& canvas, const std::vector<Vec2>& lasso, Color32 fill_color,
                           const BucketSettings& options,
                           std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);

    // F63 — forma à mão: preenche o polígono `outline` (pontos do canvas) inteiro com a cor, sem detectar
    // nada. Com `antialias`, a borda tem a cobertura exata do contorno (PolygonCoverage); sem, pinta os
    // mesmos pixels de "laço de seleção + Preencher Seleção". Respeita seleção, camada bloqueada e
    // transparência bloqueada; a cor transparente apaga.
    static RectI FillShape(Canvas& canvas, const std::vector<Vec2>& outline, Color32 fill_color, bool antialias,
                           std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);

    // F23f — só a detecção (a varinha): a região a partir de (x, y) com origem, tolerância, fechar vãos
    // e expandir/contrair; ignora a seleção atual e a borda suave, e aceita camada bloqueada ou
    // Linework (selecionar não escreve). Vazia = nada (fora do canvas ou camada atual oculta).
    [[nodiscard]] static FillMask DetectRegion(const Canvas& canvas, int32_t start_x, int32_t start_y,
                                               const BucketSettings& options);

    // Só a tolerância (o restante no padrão).
    static RectI Fill(Canvas& canvas, int32_t start_x, int32_t start_y,
                      Color32 fill_color, int tolerance = kDefaultBucketTolerance,
                      std::unordered_map<uint64_t, TilePtr>* out_old_tiles = nullptr);
};

} // namespace Draw
