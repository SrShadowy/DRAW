#pragma once

#include "renderer.hpp"

namespace Draw {

// A pilha de camadas separada em três partes em volta de UMA camada: o que está abaixo dela, ela
// mesma, e o que está acima. Serve para mostrar na tela uma camada que mudou sem recompor a pilha
// inteira (a camada riscada pela placa de vídeo, docs/GPU.md, "Camada residente"): quem mostra compõe
// "abaixo ⊕ camada ⊕ acima" e só a parte do meio muda durante o traço.
//
// Com a camada em mistura Normal simples e nada acima dela que olhe para baixo, o de cima é UMA
// imagem (`simple`). Fora disso (máscara, recorte, cor de camada, modo de mesclagem na camada ou
// acima dela) quem mostra repete, por pixel, a conta do compositor: aplica a camada com o modo dela
// e depois cada passo de `above`, em ordem. `valid` diz se a pilha se separa; `why_not`, por que não.

// Um passo de cima: camadas Normal seguidas viram uma imagem só; uma camada com modo de mesclagem,
// ou recortada pela camada do meio, é um passo sozinha.
struct SandwichStep {
    BlendMode mode = BlendMode::Normal;
    bool clipped_to_layer = false;   // do mesmo conjunto de recorte que a camada do meio (base ou recortada)
    size_t clipped_index = 0;        // posição da camada, quando recortada
    std::vector<const Layer*> layers;
};

inline constexpr size_t kMaxSandwichSteps = 6;   // cada passo é uma textura por ladrilho riscado

struct LayerSandwich {
    bool valid = false;
    const char* why_not = "";       // motivo curto, para diagnóstico ("" quando válido)
    size_t layer_index = 0;         // posição da camada no canvas
    float layer_opacity = 0;        // opacidade efetiva (a dela vezes a das pastas em volta)
    bool has_below = false;         // há camada visível abaixo
    bool has_above = false;         // há camada visível acima
    bool simple = true;             // abaixo ⊕ camada ⊕ acima, tudo em Normal
    BlendMode layer_mode = BlendMode::Normal;
    bool layer_covered = false;     // máscara ou recorte: ver ComposeSandwichCover
    // A camada do meio é recortada: `below` para antes da base dela, e ComposeSandwichClipBase dá a base.
    bool in_clip_group = false;
    std::vector<const Layer*> clip_group_below;   // a base (com o que há dentro) e as recortadas de baixo
    std::vector<SandwichStep> above;
};

[[nodiscard]] LayerSandwich ResolveLayerSandwich(const Canvas& canvas, const Layer& layer);

// Filtros prontos para Renderer::ComposeTileStraight que aceitam as camadas abaixo (ou acima) da
// camada do sanduíche. Construir uma vez por traço evita procurar a posição de cada camada a cada
// ladrilho.
[[nodiscard]] LayerFilter SandwichBelowFilter(const Canvas& canvas, const LayerSandwich& sandwich);
[[nodiscard]] LayerFilter SandwichAboveFilter(const Canvas& canvas, const LayerSandwich& sandwich);

// As camadas abaixo (ou acima) da camada do sanduíche no ladrilho (tx, ty), compostas pela mesma
// mistura do canvas (Renderer::ComposeTileStraight, I6): RGBA reto, sem papel, Tile::PIXEL_COUNT
// pixels em `out`. false = nenhuma camada dessa parte toca o ladrilho (out fica transparente).
[[nodiscard]] bool ComposeSandwichBelow(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                                        std::vector<TileRef>& scratch_refs, Color32* out);
[[nodiscard]] bool ComposeSandwichAbove(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                                        std::vector<TileRef>& scratch_refs, Color32* out);

// Um passo de cima no ladrilho, em RGBA reto, já com a opacidade no alfa e sem o recorte pela camada
// do meio. O filtro (SandwichStepFilter) é construído uma vez por traço.
[[nodiscard]] LayerFilter SandwichStepFilter(const SandwichStep& step);
[[nodiscard]] bool ComposeSandwichStep(const Canvas& canvas, const SandwichStep& step, const LayerFilter& filter,
                                       int32_t tx, int32_t ty, std::vector<TileRef>& scratch_refs, Color32* out);

// A base do conjunto de recorte da camada do meio, já com as recortadas que ficam abaixo dela: a cor
// como se a base fosse opaca e, no alfa, quanto ela cobre. false = nada no ladrilho.
[[nodiscard]] bool ComposeSandwichClipBase(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx,
                                           int32_t ty, std::vector<TileRef>& scratch_refs, Color32* out);

// Quanto da camada do meio aparece em cada pixel do ladrilho (0..255), pela máscara dela e, fora de
// um conjunto de recorte, pela base: o que o compositor aplica ao alfa e não muda durante o traço.
void ComposeSandwichCover(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty, uint8_t* out);

} // namespace Draw
