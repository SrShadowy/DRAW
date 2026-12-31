#pragma once

#include "../canvas/canvas.hpp"
#include <vector>

namespace Draw {

// Quantas pastas se sobe a partir de uma camada. Uma árvore de verdade nunca chega perto; o teto
// existe para um ciclo entre pastas (arquivo ou mensagem malformados) não travar a composição.
inline constexpr int kMaxFolderDepth = 64;

// O que vale para a camada depois de levar em conta TODAS as pastas acima dela (F38).
struct EffectiveLayerState {
    bool visible = true;     // false se a camada ou qualquer pasta ancestral estiver oculta
    float opacity = 1;       // opacidade da camada × a de cada pasta ancestral
};

// Sobe por ParentFolderId() até a raiz. Chamar fora de laço de pixel (uma vez por camada).
[[nodiscard]] EffectiveLayerState ResolveEffectiveLayerState(const Canvas& canvas, const Layer& layer) noexcept;

// A pasta composta à parte (Layer::ComposesApart) mais próxima em volta da camada, ou nullptr.
[[nodiscard]] const Layer* NearestComposedFolder(const Canvas& canvas, const Layer& layer) noexcept;

// Como ResolveEffectiveLayerState, para compor: a opacidade para na primeira pasta isolada, que
// aplica a dela (e a das pastas em volta) uma vez só, ao conteúdo já composto.
[[nodiscard]] EffectiveLayerState ResolveCompositeLayerState(const Canvas& canvas, const Layer& layer) noexcept;

// A camada aparece no canvas? (ela e todas as pastas acima visíveis)
// F25 — as pastas em volta cuja máscara vale nesta camada: até a primeira composta à parte, que aplica a
// dela (e a das de fora) ao conjunto. Como a opacidade, a máscara de uma pasta comum vale camada por camada.
[[nodiscard]] std::vector<const Layer*> MaskingFolders(const Canvas& canvas, const Layer& layer);

[[nodiscard]] bool IsLayerEffectivelyVisible(const Canvas& canvas, const Layer& layer) noexcept;

// A camada está travada, por ela mesma ou por qualquer pasta acima: não aceita tinta, filtro, mover nem
// transformar. É a pergunta de quem vai mudar pixels; `Layer::IsLocked` diz só o cadeado da própria.
[[nodiscard]] bool IsLayerLocked(const Canvas& canvas, const Layer& layer) noexcept;

// `layer` está dentro da pasta `folder_id`, em qualquer profundidade?
[[nodiscard]] bool IsInsideFolder(const Canvas& canvas, const Layer& layer, int folder_id) noexcept;

// F39 — camadas que um gesto de mover/transformar alcança, de baixo para cima e sem repetição:
// a ativa e as `selected_ids` (seleção do painel); onde uma delas é pasta, entra tudo o que está
// dentro, subpastas incluídas. Só camadas raster desbloqueadas: pasta não tem pixels, Linework e
// camada bloqueada ficam de fora. Camada oculta dentro de um grupo viaja junto, para voltar
// alinhada quando for mostrada.
[[nodiscard]] std::vector<int> CollectGestureTargets(const Canvas& canvas, const std::vector<int>& selected_ids);

// F22 — todas as camadas raster que aparecem no canvas (ela e as pastas acima visíveis), de baixo
// para cima, seja qual for a camada ativa. Bloqueada (ou dentro de pasta bloqueada) e Linework
// ficam de fora, como em CollectGestureTargets; aqui a oculta também fica.
[[nodiscard]] std::vector<int> CollectVisibleRasterTargets(const Canvas& canvas);

} // namespace Draw
