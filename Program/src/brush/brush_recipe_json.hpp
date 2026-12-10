#pragma once

#include "brush_sensors.hpp"
#include "mini_json.hpp"
#include "texture_recipe.hpp"
#include "tip_recipe.hpp"
#include <string>

namespace Draw {

// Receitas do editor de pincel no JSON dos presets (só gravadas quando existem: JSON de pincel sem
// receita fica igual). Objeto ausente, de outro tipo ou com fonte desconhecida = receita padrão.
[[nodiscard]] std::string TextureRecipeJson(const TextureRecipe& recipe);
[[nodiscard]] TextureRecipe ReadTextureRecipe(const MiniJson::JsonObject& preset);
[[nodiscard]] std::string TipRecipeJson(const TipRecipe& recipe);
[[nodiscard]] TipRecipe ReadTipRecipe(const MiniJson::JsonObject& preset);
// Bloco 5: sensores ("sensors": [{"target", "input", "curve": [[x, y], ...]}, ...]). Lista inválida
// (alvo/entrada desconhecidos, curva fora de [0, 1] ou fora de ordem) = sem sensores.
[[nodiscard]] std::string SensorsJson(const std::vector<SensorLink>& links);
[[nodiscard]] std::vector<SensorLink> ReadSensors(const MiniJson::JsonObject& preset);

} // namespace Draw
