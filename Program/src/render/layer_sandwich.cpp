#include "layer_sandwich.hpp"
#include "renderer_layer_ref.hpp"
#include "../core/layers/layer_tree.hpp"

namespace Draw {

namespace {

// Aparece na tela: visível pela cadeia de pastas e com alguma opacidade.
bool Shows(const Canvas& canvas, const Layer& layer) noexcept {
    const EffectiveLayerState state = ResolveEffectiveLayerState(canvas, layer);
    return state.visible && state.opacity > 0;
}

size_t IndexOf(const Canvas& canvas, const Layer& layer) noexcept {
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        if (canvas.GetLayer(i) == &layer) {
            return i;
        }
    }
    return canvas.LayerCount();
}

// A camada do meio tem de ser pixels puros sob mistura Normal: qualquer outra coisa muda a conta
// que o compositor faz com ela, e o sanduíche deixaria de ser a mesma imagem.
const char* WhyLayerDoesNotFit(const Canvas& canvas, const Layer& layer) noexcept {
    if (layer.Type() == LayerType::Folder) {
        return "a camada é uma pasta";
    }
    if (layer.Mode() != BlendMode::Normal) {
        return "camada com modo de mesclagem";
    }
    if (layer.HasMask()) {
        return "camada com máscara";
    }
    if (layer.IsClippingGroup()) {
        return "camada recortada pela de baixo";
    }
    if (layer.HasLayerColor()) {
        return "camada com cor de camada";
    }
    if (layer.HasBorder() || RendererDetail::HasOutlinedFolderAncestor(canvas, layer)) {
        return "camada ou pasta com contorno";
    }
    return nullptr;
}

// O que está acima só pode ser composto à parte se não olhar para baixo: mistura Normal e nenhum
// recorte preso à camada do meio (o recorte usa o alfa dela, que muda durante o traço).
const char* WhyAboveDoesNotFit(const Canvas& canvas, const Layer& above, size_t above_index,
                               const Layer& middle) noexcept {
    if (above.Mode() != BlendMode::Normal) {
        return "camada acima com modo de mesclagem";
    }
    if (above.Type() != LayerType::Folder && above.IsClippingGroup() &&
        RendererDetail::FindClippingBaseLayer(canvas, above_index) == &middle) {
        return "camada acima recortada por esta";
    }
    return nullptr;
}

} // namespace

LayerSandwich ResolveLayerSandwich(const Canvas& canvas, const Layer& layer) noexcept {
    LayerSandwich sandwich;
    sandwich.layer_index = IndexOf(canvas, layer);
    if (sandwich.layer_index >= canvas.LayerCount()) {
        sandwich.why_not = "camada fora do documento";
        return sandwich;
    }
    if (const char* why = WhyLayerDoesNotFit(canvas, layer)) {
        sandwich.why_not = why;
        return sandwich;
    }
    sandwich.layer_opacity = ResolveEffectiveLayerState(canvas, layer).opacity;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* other = canvas.GetLayer(i);
        if (!other || other == &layer || !Shows(canvas, *other)) {
            continue;
        }
        // Pasta sem contorno não desenha nada por si: só os filhos contam, cada um na sua vez.
        const bool draws = other->Type() != LayerType::Folder || other->HasBorder();
        if (!draws) {
            continue;
        }
        if (i < sandwich.layer_index) {
            sandwich.has_below = true;
            continue;
        }
        sandwich.has_above = true;
        if (const char* why = WhyAboveDoesNotFit(canvas, *other, i, layer)) {
            sandwich.why_not = why;
            return sandwich;
        }
    }
    sandwich.valid = true;
    return sandwich;
}

bool ComposeSandwichBelow(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                          std::vector<TileRef>& scratch_refs, Color32* out) {
    const Layer* middle = canvas.GetLayer(sandwich.layer_index);
    const LayerFilter below = [&canvas, &sandwich, middle](const Layer& layer) {
        // A ordem é a do canvas: aceita o que vem antes da camada do meio.
        for (size_t i = 0; i < sandwich.layer_index; ++i) {
            if (canvas.GetLayer(i) == &layer) {
                return &layer != middle;
            }
        }
        return false;
    };
    return Renderer::ComposeTileStraight(canvas, tx, ty, below, scratch_refs, out);
}

bool ComposeSandwichAbove(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                          std::vector<TileRef>& scratch_refs, Color32* out) {
    const LayerFilter above = [&canvas, &sandwich](const Layer& layer) {
        for (size_t i = sandwich.layer_index + 1; i < canvas.LayerCount(); ++i) {
            if (canvas.GetLayer(i) == &layer) {
                return true;
            }
        }
        return false;
    };
    return Renderer::ComposeTileStraight(canvas, tx, ty, above, scratch_refs, out);
}

} // namespace Draw
