#pragma once

#include "texture_recipe.hpp"
#include <cstdint>
#include <vector>

namespace Draw {

// Texturas procedurais sem costura (editor, bloco 2): brilho 0..255 (branco = 255), lado `size`,
// periódicas nos dois eixos — a repetição no canvas não mostra emenda. Determinísticas pela semente.
// Fonte que não é procedural (Baked, Image) devolve vazio.
[[nodiscard]] std::vector<uint8_t> GenerateProceduralTexture(TextureSource source, int size, int detail,
                                                             uint32_t seed);

} // namespace Draw
