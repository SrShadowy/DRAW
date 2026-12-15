#pragma once

#include <string>

namespace Draw {

// Nome, para quem abriu o arquivo, de um tipo de nó do Krita que o DRAW não abre ("shapelayer" →
// "camada vetorial"). Tipo desconhecido sai como veio.
[[nodiscard]] std::string KraNodeKindLabel(const std::string& nodetype);

} // namespace Draw
