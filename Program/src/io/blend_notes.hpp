#pragma once

#include "draw_io.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace Draw {

// Avisos de mesclagem ao abrir .kra e .psd: a camada entra, mas aparece diferente do original.

// Nome de um modo que o DRAW não tem, a partir da chave do formato ("pin_light", "pLit"). Chave
// desconhecida volta como veio.
[[nodiscard]] std::string MissingBlendModeLabel(std::string_view key);

// Camada cujo modo não tem par e abriu como Normal.
void NoteMissingBlendMode(const std::string& layer_name, std::string_view key, DrawLoadReport& report);

// Pasta com modo próprio: o DRAW mistura as camadas de dentro direto com o que está embaixo.
void NoteFolderBlendMode(const std::string& folder_name, DrawLoadReport& report);

// Pastas isoladas no original (as que não são "passar através"): só fazem diferença se houver dentro
// uma camada com modo diferente de Normal. Chamar com o documento já montado.
void NoteIsolatedFolders(const Canvas& canvas, const std::vector<int>& isolated_folder_ids,
                         DrawLoadReport& report);

} // namespace Draw
