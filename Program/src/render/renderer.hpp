#pragma once

#include "../core/canvas/canvas.hpp"
#include "tile_pixel_convert.hpp"
#include "tile_projection_cache.hpp"
#include "tile_compositor_pool.hpp"
#include <functional>
#include <memory>
#include <vector>
#include <utility>
#include <cstdint>

namespace Draw {

// Referência resolvida para um ladrilho de camada (Invariante I5)
struct TileRef {
    const Color32* pixels = nullptr;
    const Color32* mask_pixels = nullptr;
    const Color32* clip_pixels = nullptr;
    // Máscaras das pastas comuns em volta (F25), aplicadas depois da da camada. Nulo = nenhuma no ladrilho.
    std::shared_ptr<const std::vector<const Color32*>> folder_masks;
    BlendMode mode = BlendMode::Normal;
    float opacity = 1.0f;
    bool has_layer_color = false;
    Color32 layer_color;
    Color32 sub_color;
    int layer_id = 0;
    size_t canvas_layer_idx = 0;
    uint32_t layer_revision = 0;
    uint32_t tile_revision = 0;
    // Efeito de grupo: o ladrilho é composto num buffer próprio (com a borda aplicada) e vive
    // enquanto a referência viver. Fora disso, pixels aponta direto para o ladrilho da camada.
    std::shared_ptr<std::vector<Color32>> owned_pixels;
    // Pasta isolada: as referências do conteúdo dela, no lugar de `pixels` (nulo). São compostas na
    // hora de misturar, só no trecho pedido; com a base no cache, nem isso.
    std::shared_ptr<const std::vector<TileRef>> content;
    // Recorte por uma pasta: o alfa do conteúdo dela, no lugar de `clip_pixels`, composto como `content`.
    std::shared_ptr<const std::vector<TileRef>> clip_content;
    // Conjunto de recorte: `content` é a base, misturada direto na pilha, e estas são as recortadas por
    // ela, que mantêm a transparência da base (renderer_clip.cpp).
    std::shared_ptr<std::vector<TileRef>> clipped;
};

// Camadas aceitas numa composição parcial (F23c). Vale além das regras de sempre (visível, opacidade).
using LayerFilter = std::function<bool(const Layer&)>;

// Orçamento total de memória do cache de projeção, dividido entre os trabalhadores.
// 384 MB comporta 12 trabalhadores com 32 MB cada (128 ladrilhos) sem pressionar
// o orçamento de camadas (F5a) nem a RAM do documento.
inline constexpr size_t kProjectionCacheTotalBytes = 384u * 1024u * 1024u;
// Piso por trabalhador: abaixo disso o cache invalida antes de cobrir o viewport
// (medido: 8 MB = 32 ladrilhos < 45 visíveis a 100% => invalida a cada dab).
inline constexpr size_t kProjectionCacheMinBytesPerWorker = 16u * 1024u * 1024u;
// Teto por trabalhador: acima disso o cache não paga o custo de varrer o LRU.
inline constexpr size_t kProjectionCacheMaxBytesPerWorker = 128u * 1024u * 1024u;
// Teto de trabalhadores medido: acima de 12 a eficiência cai para 44% (saturação de banda).
inline constexpr size_t kMaxCompositorWorkers = 12;

// Orquestrador Canônico de Composição do Viewport e Ladrilhos (Invariantes I5, I6)
//
// Composição é paralela por ladrilho: cada trabalhador possui buffers privados, escolhidos pelo
// `worker_index` fixo do pool. O cache de projeção é do LADRILHO (CacheOf: um dos caches, escolhido
// pela posição) e fica atrás de uma trava, porque qualquer trabalhador pode compor qualquer
// ladrilho (roubo de trabalho no pool). O cache só guarda resultados exatos, então a saída
// independe da escala de threads e de quem compôs o quê (bit-exato em tests/test_tile_composite.cpp).
class Renderer {
public:
    // `worker_count == 0` dimensiona pelo hardware, reservando um núcleo para a UI.
    explicit Renderer(size_t worker_count = 0);
    ~Renderer() noexcept = default;

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Recompõe os ladrilhos que interceptam a região retangular na superfície alvo
    void CompositeRect(const Canvas& canvas, TileSurface& target_surface, const RectI& dirty_rect);

    // Recompõe um único ladrilho (256x256). Retorna false se o ladrilho for completamente transparente/vazio.
    bool CompositeTile(const Canvas& canvas, int32_t tx, int32_t ty, TileSurface& out_tile_surface);

    // Recompõe uma lista de ladrilhos (tx, ty) sujos para uma única superfície de saída
    void CompositeTiles(const Canvas& canvas, TileSurface& target_surface, const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles);

    // Recompõe cada ladrilho para sua respectiva superfície em paralelo.
    // `out_surfaces[i]` corresponde a `tiles[i]`; o resultado por ladrilho indica se
    // havia conteúdo (0 = completamente transparente).
    // `dirty_rects` (opcional, mesmo índice, pixels do canvas, x1/y1 exclusivos): só esse trecho do
    // ladrilho é recomposto e gravado; retângulo vazio = ladrilho inteiro. Quem passa um trecho
    // garante que o resto da superfície já tem a composição atual.
    [[nodiscard]] std::vector<uint8_t> CompositeTilesInto(
        const Canvas& canvas,
        const std::vector<std::pair<int32_t, int32_t>>& tiles,
        const std::vector<TileSurface>& out_surfaces,
        const std::vector<RectI>* dirty_rects = nullptr);

    // Resolve antecipadamente as camadas que tocam o ladrilho (tx, ty) UMA VEZ por ladrilho.
    // `accept` (opcional) restringe às camadas aceitas; o recorte continua usando a base pela ordem.
    static void ResolveTileLayers(const Canvas& canvas, int32_t tx, int32_t ty, std::vector<TileRef>& out_refs,
                                  const LayerFilter* accept = nullptr);

    // Camada ou pasta com efeito de contorno: compõe o conteúdo (a própria camada, ou os filhos da
    // pasta) numa região maior que o ladrilho (para a borda atravessar a fronteira sem costura),
    // aplica a borda e devolve uma referência sintética.
    static void AddOutlinedRef(const Canvas& canvas, int32_t tx, int32_t ty,
                               const Layer& layer, const LayerFilter* accept,
                               std::vector<TileRef>& out_refs);

    // F23c — composição do ladrilho (tx, ty) em RGBA reto, sem papel, só com as camadas de `accept`, pela
    // mesma mistura do canvas (BlendLayerRow, I6). `out` = Tile::PIXEL_COUNT pixels. Sem cache de
    // projeção: é para leitura pontual (detecção do balde), não para a tela. false = nenhuma camada
    // toca o ladrilho (out fica transparente).
    static bool ComposeTileStraight(const Canvas& canvas, int32_t tx, int32_t ty, const LayerFilter& accept,
                                    std::vector<TileRef>& scratch_refs, Color32* out);

    // Cor de fundo do canvas (papel)
    void SetPaperColor(Color32 color) noexcept { paper_color_ = color; }
    [[nodiscard]] Color32 PaperColor() const noexcept { return paper_color_; }

    // O primeiro dos caches de projeção (mantido para inspeção e testes). Só com a composição ociosa.
    [[nodiscard]] TileProjectionCache& ProjectionCache() noexcept { return caches_.front()->cache; }
    [[nodiscard]] const TileProjectionCache& ProjectionCache() const noexcept { return caches_.front()->cache; }

    // Soma dos contadores de todos os caches (diagnóstico).
    [[nodiscard]] TileProjectionCache::Stats TotalCacheStats() const noexcept;
    void ResetCacheStats() noexcept;

    // Invalida a projeção de todos os trabalhadores (reordenação de camadas, undo, etc.)
    void InvalidateProjectionCaches() noexcept;

    // Define o orçamento TOTAL de memória do cache de projeção, dividido entre os
    // trabalhadores. Aplicar apenas com a composição ociosa.
    void SetProjectionCacheBudget(size_t total_bytes) noexcept;

    [[nodiscard]] size_t ProjectionCacheBudget() const noexcept { return projection_cache_budget_; }
    [[nodiscard]] size_t WorkerCount() const noexcept { return pool_.WorkerCount(); }

private:
    // Buffers privados de um trabalhador. Reutilizados entre ladrilhos para não
    // pagar alocação de 256 KB por ladrilho.
    struct WorkerScratch {
        std::vector<TileRef> refs;
        std::vector<Color32> composite;
    };

    Color32 paper_color_{255, 255, 255, 255};

    TileCompositorPool pool_;
    std::vector<std::unique_ptr<LockedProjectionCache>> caches_;
    std::vector<WorkerScratch> scratch_;
    size_t projection_cache_budget_ = kProjectionCacheTotalBytes;

    void CompositeSingleTile(
        const Canvas& canvas,
        int32_t tx, int32_t ty,
        int32_t clip_x0, int32_t clip_x1,
        int32_t clip_y0, int32_t clip_y1,
        const TileSurface& surface,
        bool is_tile_local,
        WorkerScratch& scratch,
        LockedProjectionCache& cache,
        bool resolve_layers = true
    );

    // O cache de projeção do ladrilho (tx, ty): sempre o mesmo, seja quem for que o componha.
    [[nodiscard]] LockedProjectionCache& CacheOf(int32_t tx, int32_t ty) noexcept;
};

} // namespace Draw
