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

// A base de recorte da camada em `layer_idx`, ou nullptr: a primeira não recortada abaixo dela na
// mesma pasta. Pode ser uma pasta (com alguma camada dentro): recorta o conjunto.
[[nodiscard]] const Layer* FindClippingBaseLayer(const Canvas& canvas, size_t layer_idx) noexcept;

// A base com que a camada forma um conjunto de recorte, ou nullptr: base oculta, de outra pasta ou com
// contorno próprio só empresta o alfa (MakeLeafLayerRef), e camada não recortada não tem base.
[[nodiscard]] const Layer* ClipGroupBase(const Canvas& canvas, size_t layer_idx) noexcept;

// A base inteira passa pelo filtro? Numa composição parcial sem ela, a recortada só usa o alfa.
[[nodiscard]] bool ClipGroupAccepted(const Canvas& canvas, const Layer& base, const LayerFilter* accept);

// A recortada como membro do conjunto: sem recorte e só com a opacidade dela.
[[nodiscard]] bool MakeClipGroupMemberRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                          TileRef& out) noexcept;

// Junta `member` à base, que é o fim de `refs`; a base passa a ser um conjunto na primeira vez.
void AddToClipGroup(const Canvas& canvas, const Layer& base, const TileRef& member, std::vector<TileRef>& refs);

// A base com o conteúdo de pasta já composto em `pixels`, quando dá no mesmo, para não o compor duas vezes.
[[nodiscard]] std::vector<TileRef> FlattenClipBase(const std::vector<TileRef>& base, Color32* pixels,
                                                   const TileSpan& span);

// A base como se fosse opaca (cor) e quanto ela cobre (alfa). `behind` é a pilha antes dela e `result`,
// depois: um modo de mesclagem na base conta com o que está embaixo.
void ComposeClipBase(const std::vector<TileRef>& base, const Color32* behind, const Color32* result,
                     Color32* out, const TileSpan& span);
void BlendClipGroup(const TileRef& group, Color32* accum, const TileSpan& span);

// O conteúdo de uma pasta sobre transparente, em `out`, só dentro de `span`.
void ComposeContent(const std::vector<TileRef>& content, Color32* out, const TileSpan& span);

// Recorta `out` pelo que a pasta desenha no ladrilho. false = ela não desenha nada ali.
[[nodiscard]] bool ClipToFolder(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& folder, TileRef& out);

// Junta em `out_refs` as referências das camadas cujo dono é `scope`: a pasta composta à parte
// (Layer::ComposesApart) mais próxima em volta delas, ou nullptr na pilha do documento. `only_inside` deixa só o que está dentro dessa pasta comum.
void CollectScopeRefs(const Canvas& canvas, int32_t tx, int32_t ty, const Layer* scope,
                      const LayerFilter* accept, std::vector<TileRef>& out_refs,
                      const Layer* only_inside = nullptr);

// Pasta isolada sem contorno: uma referência com o conteúdo a compor, o modo e a opacidade da pasta.
void AddIsolatedRef(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& folder,
                    const LayerFilter* accept, std::vector<TileRef>& out_refs);

// Junta a `out` as máscaras das pastas em volta de `layer` (MaskingFolders) no ladrilho.
void AddFolderMasks(const Canvas& canvas, int32_t tx, int32_t ty, const Layer& layer, TileRef& out);

// Esconde de `pixels` (um ladrilho) o que a máscara da pasta composta à parte `folder` esconde.
void HideByOwnMask(const Layer& folder, int32_t tx, int32_t ty, Color32* pixels);

// Assinatura do conteúdo de uma pasta: pintar ou mudar uma camada de dentro invalida a projeção.
[[nodiscard]] uint32_t MixContentRevision(uint32_t revision, const TileRef& ref) noexcept;

// Como MakeLeafLayerRef, sem olhar o recorte: a camada como seria se não fosse recortada.
[[nodiscard]] bool MakeUnclippedLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                         const Layer& layer, const LayerFilter* accept, TileRef& out) noexcept;

// Referência de uma camada de pixels no ladrilho (tx, ty): visibilidade e opacidade pela cadeia de
// pastas, máscara e base de recorte. false = a camada não aparece nesse ladrilho.
[[nodiscard]] bool MakeLeafLayerRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx,
                                    const Layer& layer, const LayerFilter* accept, TileRef& out);

} // namespace Draw::RendererDetail
