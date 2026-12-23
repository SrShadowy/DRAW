#pragma once

#include "../brush/brush_tile_stamper.hpp"
#include "../brush/color_math.hpp"
#include "../core/layers/layer.hpp"

namespace Draw {

// Onde balde, degradê, preencher e limpar escrevem na camada: nos pixels ou, com a máscara como alvo
// de pintura (F25), nela. Na máscara a cor vira QUANTO ESCONDE, pela mesma regra do pincel (preto
// esconde, branco revela, transparente revela), e a transparência bloqueada da camada não conta.
struct WriteTarget {
    SparseGrid& grid;
    bool lock_alpha = false;
    bool is_mask = false;

    [[nodiscard]] static WriteTarget Of(Layer& layer) noexcept {
        if (layer.PaintsOnMask()) {
            return WriteTarget{layer.MaskGrid(), false, true};
        }
        return WriteTarget{layer.Grid(), layer.IsLockTransparency(), false};
    }
    [[nodiscard]] Color32 Ink(Color32 color) const noexcept {
        if (!is_mask) {
            return color;
        }
        const double hide = color.a == 0 ? kMaskHideNothing : MaskHideForColor(color);
        return Color32(0, 0, 0, static_cast<uint8_t>(hide + kHalfUnit));
    }
};

} // namespace Draw
