#pragma once

#include "renderer.hpp"

// Peça interna do compositor, dividida entre a pilha normal (renderer.cpp) e a composição do
// conteúdo de uma camada ou pasta com contorno (renderer_outline.cpp).

namespace Draw::RendererDetail {

// A camada que serve de base de recorte para a camada em `layer_idx` (a primeira não recortada
// abaixo dela, fora as pastas), ou nullptr.
[[nodiscard]] const Layer* FindClippingBaseLayer(const Canvas& canvas, size_t layer_idx) noexcept;

// Alguma pasta em volta da camada tem contorno? (As camadas de dentro entram na referência dela.)
[[nodiscard]] bool HasOutlinedFolderAncestor(const Canvas& canvas, const Layer& layer) noexcept;

// Como MakeLeafLayerRef, sem olhar o recorte: a camada como seria se não fosse recortada.
[[nodiscard]] bool MakeUnclippedLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                         const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept;

// Referência de uma camada de pixels no ladrilho (tx, ty): visibilidade e opacidade pela cadeia de
// pastas, máscara e base de recorte. false = a camada não aparece nesse ladrilho.
[[nodiscard]] bool MakeLeafLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                    const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept;

} // namespace Draw::RendererDetail
