#pragma once

#include "renderer.hpp"

// Peça interna do compositor, dividida entre a pilha normal (renderer.cpp) e a composição do
// conteúdo de uma camada ou pasta com contorno (renderer_outline.cpp).

namespace Draw::RendererDetail {

// Trecho do ladrilho a compor, em pixels locais (x1/y1 exclusivos).
struct TileSpan {
    int32_t x0 = 0;
    int32_t y0 = 0;
    int32_t x1 = Tile::SIZE;
    int32_t y1 = Tile::SIZE;

    [[nodiscard]] bool IsEmpty() const noexcept { return x1 <= x0 || y1 <= y0; }
    [[nodiscard]] size_t Width() const noexcept { return static_cast<size_t>(x1 - x0); }
    [[nodiscard]] size_t RowStart(int32_t row) const noexcept {
        return static_cast<size_t>(row) * Tile::SIZE + static_cast<size_t>(x0);
    }
};

// Mistura a referência por cima de `accum` (ladrilho inteiro), só dentro de `span`. Toda referência
// de ResolveTileLayers passa por aqui: a de uma pasta isolada não tem pixels prontos.
void BlendTileRef(const TileRef& ref, Color32* accum, const TileSpan& span = {});

// A camada que serve de base de recorte para a camada em `layer_idx` (a primeira não recortada
// abaixo dela, fora as pastas), ou nullptr.
[[nodiscard]] const Layer* FindClippingBaseLayer(const Canvas& canvas, size_t layer_idx) noexcept;

// Junta em `out_refs` as referências das camadas cujo dono é `scope`: a pasta composta à parte
// (Layer::ComposesApart) mais próxima em volta delas, ou nullptr na pilha do documento.
void CollectScopeRefs(const Canvas& canvas, int32_t tx, int32_t ty, const Layer* scope,
                      const LayerFilter* accept, std::vector<TileRef>& out_refs);

// Pasta isolada sem contorno: uma referência com o conteúdo a compor, o modo e a opacidade da pasta.
void AddIsolatedRef(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& folder,
                    const LayerFilter* accept, std::vector<TileRef>& out_refs);

// Assinatura do conteúdo de uma pasta: pintar ou mudar uma camada de dentro invalida a projeção.
[[nodiscard]] uint32_t MixContentRevision(uint32_t revision, const TileRef& ref) noexcept;

// Como MakeLeafLayerRef, sem olhar o recorte: a camada como seria se não fosse recortada.
[[nodiscard]] bool MakeUnclippedLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                         const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept;

// Referência de uma camada de pixels no ladrilho (tx, ty): visibilidade e opacidade pela cadeia de
// pastas, máscara e base de recorte. false = a camada não aparece nesse ladrilho.
[[nodiscard]] bool MakeLeafLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                    const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept;

} // namespace Draw::RendererDetail
