#pragma once

#include "draw_io.hpp"
#include <string>
#include <string_view>

namespace Draw {

// Avisos de mesclagem ao abrir .kra e .psd: a camada entra, mas aparece diferente do original.

// Nome de um modo que o DRAW não tem, a partir da chave do formato ("pin_light", "pLit"). Chave
// desconhecida volta como veio.
[[nodiscard]] std::string MissingBlendModeLabel(std::string_view key);

// Camada ou pasta cujo modo não tem par e abriu como Normal.
void NoteMissingBlendMode(const std::string& layer_name, std::string_view key, DrawLoadReport& report);

} // namespace Draw
