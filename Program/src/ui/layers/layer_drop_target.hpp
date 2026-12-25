#pragma once

#include "../../core/layers/layer_arrangement.hpp"

namespace Draw {

// Recuo das linhas de dentro de pasta no painel; a marca de soltar usa o mesmo, para mostrar o nível.
inline constexpr int kFolderIndentPx = 18;
inline constexpr int kMaxIndentedFolders = 4;

// Onde cai uma camada solta na linha da camada `layer_idx`, a `part` da altura dela (0 = topo, 1 = base).
// `next_idx` é a camada da linha de baixo (-1 = não há). A base da última linha de uma pasta (e a de uma
// pasta recolhida) é a borda: dali para baixo já é fora dela. Sem isso não dava para soltar entre duas pastas.
[[nodiscard]] LayerDrop ResolveLayerDrop(const Canvas& canvas, int layer_idx, int next_idx, double part);

// Solta no vazio debaixo da lista: embaixo de tudo, fora de qualquer pasta.
[[nodiscard]] LayerDrop DropUnderEverything() noexcept;

// O destino é entrar na pasta da linha, e não ficar ao lado dela.
[[nodiscard]] bool DropsIntoFolder(const Canvas& canvas, const LayerDrop& drop) noexcept;

// Recuo, em pixels, das linhas de dentro da pasta `parent_id` (0 = raiz).
[[nodiscard]] int DropIndentPx(const Canvas& canvas, int parent_id) noexcept;

} // namespace Draw
