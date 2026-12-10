#pragma once

#include "brush_params.hpp"
#include "texture_recipe.hpp"
#include "tip_recipe.hpp"
#include <string>
#include <memory>
#include <vector>

namespace Draw {

struct BrushPreset {
    std::string id;
    std::string name = "Novo Pincel";
    std::string category = "Pintura"; // "Caneta", "Pintura", "Efeitos", "Custom"
    BrushParams params;
    std::string tip_image_path; // Caminho de arquivo caso importado do disco
    // Ponta animada (.gih importado): um PNG por quadro, o 1º igual a tip_image_path.
    std::vector<std::string> tip_frame_paths;
    // F19: máscara da textura de padrão já processada (PNG cinza, 255 − valor, como as pontas).
    std::string texture_path;
    // Editor, bloco 2: como a textura foi feita (imagem ajustável ou procedural), para reeditar.
    // Fonte Baked = só a máscara de texture_path (o de antes; nada a mais no JSON).
    TextureRecipe texture_recipe;
    // Editor, bloco 3: ponta gerada por código (Baked = imagem/desenho/redonda, o de antes).
    TipRecipe tip_recipe;
    bool is_builtin = false;
};

} // namespace Draw
