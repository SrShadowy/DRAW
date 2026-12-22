#pragma once

#include "renderer.hpp"

namespace Draw {

// A pilha de camadas separada em três partes em volta de UMA camada: o que está abaixo dela, ela
// mesma, e o que está acima. Serve para mostrar na tela uma camada que mudou sem recompor a pilha
// inteira (a camada riscada pela placa de vídeo, docs/GPU.md, "Camada residente"): quem mostra compõe
// "abaixo ⊕ camada ⊕ acima" e só a parte do meio muda durante o traço.
//
// A separação só é a mesma conta do compositor quando a camada entra por mistura Normal simples e
// nada acima dela depende do que está embaixo. `valid` diz se é o caso; `why_not` diz por que não.
struct LayerSandwich {
    bool valid = false;
    const char* why_not = "";       // motivo curto, para diagnóstico ("" quando válido)
    size_t layer_index = 0;         // posição da camada no canvas
    float layer_opacity = 0;        // opacidade efetiva (a dela vezes a das pastas em volta)
    bool has_below = false;         // há camada visível abaixo
    bool has_above = false;         // há camada visível acima
};

[[nodiscard]] LayerSandwich ResolveLayerSandwich(const Canvas& canvas, const Layer& layer) noexcept;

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

} // namespace Draw
