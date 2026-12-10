#pragma once

#include "../../brush/brush_params.hpp"
#include "../../brush/brush_tip.hpp"
#include "../../brush/texture_recipe.hpp"
#include <QImage>
#include <QString>
#include <memory>

namespace Draw {

// F19 — textura de padrão. A máscara é guardada como PNG cinza (255 − valor), o mesmo formato das
// pontas, e recarregada como BrushTip (8 bits) de até kMaxTextureDimension.

// Ajustes do padrão do Krita (KisTextureMaskInfo), aplicados nesta ordem: cinza sobre branco →
// −brilho → contraste em torno de 0,5 → limitar → inverter → corte (política 1: fora vira 0;
// política 2: fora vira 1). `scale` redimensiona o padrão antes (suave, mínimo 2×2).
struct PatternAdjust {
    double scale = 1;
    double brightness{};
    double contrast = 1;
    bool invert = false;
    int cutoff_policy{};
    int cutoff_left{};
    int cutoff_right = 255;
};

// Padrão (qualquer imagem) -> imagem cinza pronta para gravar (cinza = 255 − valor da máscara).
[[nodiscard]] QImage PatternToTextureImage(const QImage& pattern, const PatternAdjust& adjust);
[[nodiscard]] std::shared_ptr<BrushTip> TextureFromFile(const QString& png_path);

// Editor, bloco 2: os ajustes da receita como PatternAdjust, e a textura refeita da receita (imagem
// ajustável ou procedural) pela mesma cadeia do "Importar Textura". Nula = fonte fixa ou falhou.
[[nodiscard]] PatternAdjust AdjustFromRecipe(const TextureRecipe& recipe);
[[nodiscard]] std::shared_ptr<BrushTip> TextureFromRecipe(const TextureRecipe& recipe);

} // namespace Draw
