#include "layer_sandwich.hpp"
#include "renderer_layer_ref.hpp"
#include "blend_row.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <unordered_set>
#include <utility>

namespace Draw {

namespace {

LayerFilter FilterFor(std::unordered_set<const Layer*> accepted) {
    return [accepted = std::move(accepted)](const Layer& layer) { return accepted.count(&layer) != 0; };
}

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

// A camada do meio tem de ser pixels que entram na pilha por uma conta por pixel. O contorno não é:
// ele olha a vizinhança.
const char* WhyLayerDoesNotFit(const Canvas& canvas, const Layer& layer) noexcept {
    if (layer.Type() == LayerType::Folder) {
        return "a camada é uma pasta";
    }
    if (layer.PaintsOnMask()) {   // o traço não é nos pixels da camada
        return "pintando a máscara";
    }
    if (layer.HasBorder()) {
        return "camada com contorno";
    }
    if (NearestComposedFolder(canvas, layer) != nullptr) {
        return "dentro de pasta isolada ou com contorno";
    }
    return nullptr;
}

constexpr uint32_t kOpaque = 255;

// O modo com que o passo entra na pilha depois de composto sozinho. O limiar de 1 bit já foi
// decidido ali (não olha para baixo): o que sobra é uma imagem comum.
BlendMode StepMode(const Layer& layer) noexcept {
    const bool plain_folder = layer.Type() == LayerType::Folder && !layer.IsolatesContent();
    if (plain_folder || layer.Mode() == BlendMode::BinaryThreshold) {
        return BlendMode::Normal;
    }
    return layer.Mode();
}

bool ClippedBy(const Canvas& canvas, size_t index, const Layer& base) noexcept {
    const Layer* layer = canvas.GetLayer(index);
    return layer && layer->Type() != LayerType::Folder && layer->IsClippingGroup() &&
           RendererDetail::FindClippingBaseLayer(canvas, index) == &base;
}

// Junta a camada de cima aos passos. nullptr = coube; senão, por que não.
const char* AddAbove(const Canvas& canvas, const Layer& above, size_t index, const Layer& middle,
                     LayerSandwich& sandwich) {
    SandwichStep step;
    step.mode = StepMode(above);
    step.clipped_to_layer = ClippedBy(canvas, index, middle);
    step.clipped_index = index;
    if (step.clipped_to_layer && above.HasBorder()) {
        return "camada com contorno recortada por esta";   // o recorte entra antes do contorno
    }
    if (step.clipped_to_layer && above.Mode() == BlendMode::BinaryThreshold) {
        return "camada de limiar recortada por esta";   // o limiar é decidido depois do recorte
    }
    const bool plain = step.mode == BlendMode::Normal && !step.clipped_to_layer;
    std::vector<SandwichStep>& steps = sandwich.above;
    const bool joins = plain && !steps.empty() && steps.back().mode == BlendMode::Normal &&
                       !steps.back().clipped_to_layer;
    if (!joins) {
        if (steps.size() == kMaxSandwichSteps) {
            return "muitas camadas com modo de mesclagem acima";
        }
        steps.push_back(std::move(step));
    }
    std::vector<const Layer*>& layers = steps.back().layers;
    layers.push_back(&above);
    if (above.Type() == LayerType::Folder) {   // só chega aqui a composta à parte, com os filhos dentro dela
        for (size_t i = 0; i < canvas.LayerCount(); ++i) {
            const Layer* child = canvas.GetLayer(i);
            if (child && IsInsideFolder(canvas, *child, above.Id())) {
                if (ClippedBy(canvas, i, middle)) {
                    return "pasta composta à parte recortada por esta";
                }
                layers.push_back(child);
            }
        }
    }
    sandwich.simple = sandwich.simple && plain;
    return nullptr;
}

} // namespace

LayerSandwich ResolveLayerSandwich(const Canvas& canvas, const Layer& layer) {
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
    // O compositor esconde a camada (e as de dentro de uma pasta oculta) antes de qualquer mistura.
    // Sem isto a camada residente apareceria na tela mesmo com a camada ou uma pasta em volta oculta.
    const EffectiveLayerState effective = ResolveEffectiveLayerState(canvas, layer);
    if (!effective.visible) {
        sandwich.why_not = "a camada está oculta";
        return sandwich;
    }
    if (effective.opacity <= 0) {
        sandwich.why_not = "camada com opacidade zero";
        return sandwich;
    }
    sandwich.layer_opacity = effective.opacity;
    sandwich.layer_mode = layer.Mode();
    sandwich.layer_covered = layer.MaskHides() || layer.IsClippingGroup();
    sandwich.simple = layer.Mode() == BlendMode::Normal && !sandwich.layer_covered && !layer.HasLayerColor();
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* other = canvas.GetLayer(i);
        if (!other || other == &layer || !Shows(canvas, *other)) {
            continue;
        }
        // Pasta comum não desenha nada por si: só os filhos contam, cada um na sua vez.
        const bool draws = other->Type() != LayerType::Folder || other->ComposesApart();
        if (!draws || NearestComposedFolder(canvas, *other) != nullptr) {   // vem na pasta dela
            continue;
        }
        if (i < sandwich.layer_index) {
            sandwich.has_below = true;
            continue;
        }
        sandwich.has_above = true;
        if (const char* why = AddAbove(canvas, *other, i, layer, sandwich)) {
            sandwich.why_not = why;
            return sandwich;
        }
    }
    sandwich.valid = true;
    return sandwich;
}

LayerFilter SandwichBelowFilter(const Canvas& canvas, const LayerSandwich& sandwich) {
    std::unordered_set<const Layer*> accepted;
    const size_t end = sandwich.layer_index < canvas.LayerCount() ? sandwich.layer_index : canvas.LayerCount();
    for (size_t i = 0; i < end; ++i) {
        if (const Layer* layer = canvas.GetLayer(i)) {
            accepted.insert(layer);
        }
    }
    return FilterFor(std::move(accepted));
}

LayerFilter SandwichAboveFilter(const Canvas& canvas, const LayerSandwich& sandwich) {
    std::unordered_set<const Layer*> accepted;
    const size_t begin = sandwich.layer_index < canvas.LayerCount() ? sandwich.layer_index + 1 : canvas.LayerCount();
    for (size_t i = begin; i < canvas.LayerCount(); ++i) {
        if (const Layer* layer = canvas.GetLayer(i)) {
            accepted.insert(layer);
        }
    }
    return FilterFor(std::move(accepted));
}

bool ComposeSandwichBelow(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                          std::vector<TileRef>& scratch_refs, Color32* out) {
    const LayerFilter below = SandwichBelowFilter(canvas, sandwich);
    return Renderer::ComposeTileStraight(canvas, tx, ty, below, scratch_refs, out);
}

bool ComposeSandwichAbove(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                          std::vector<TileRef>& scratch_refs, Color32* out) {
    const LayerFilter above = SandwichAboveFilter(canvas, sandwich);
    return Renderer::ComposeTileStraight(canvas, tx, ty, above, scratch_refs, out);
}

LayerFilter SandwichStepFilter(const SandwichStep& step) {
    return FilterFor(std::unordered_set<const Layer*>(step.layers.begin(), step.layers.end()));
}

bool ComposeSandwichStep(const Canvas& canvas, const SandwichStep& step, const LayerFilter& filter, int32_t tx,
                         int32_t ty, std::vector<TileRef>& scratch_refs, Color32* out) {
    if (!step.clipped_to_layer) {
        return Renderer::ComposeTileStraight(canvas, tx, ty, filter, scratch_refs, out);
    }
    std::fill_n(out, Tile::PIXEL_COUNT, Color32::Transparent());
    TileRef ref{};
    if (!RendererDetail::MakeUnclippedLayerRef(canvas, tx, ty, step.clipped_index, *step.layers.front(), nullptr,
                                               ref)) {
        return false;
    }
    for (int32_t row = 0; row < Tile::SIZE; ++row) {
        BlendLayerRow(ref, out, static_cast<size_t>(row) * Tile::SIZE);
    }
    return true;
}

void ComposeSandwichCover(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty, uint8_t* out) {
    std::fill_n(out, Tile::PIXEL_COUNT, static_cast<uint8_t>(kOpaque));
    const Layer& layer = *canvas.GetLayer(sandwich.layer_index);
    const Tile* mask = layer.MaskHides() ? layer.MaskGrid().GetTile(tx, ty) : nullptr;
    if (mask) {
        const Color32* hidden = mask->Data();
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            out[i] = static_cast<uint8_t>(kOpaque - hidden[i].a);
        }
    }
    if (!layer.IsClippingGroup()) {
        return;
    }
    const Layer* base = RendererDetail::FindClippingBaseLayer(canvas, sandwich.layer_index);
    const Tile* base_tile = base ? base->Grid().GetTile(tx, ty) : nullptr;
    if (!base_tile) {   // sem base no ladrilho a camada recortada não aparece
        std::fill_n(out, Tile::PIXEL_COUNT, uint8_t{});
        return;
    }
    const Color32* clip = base_tile->Data();
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        out[i] = static_cast<uint8_t>(static_cast<uint32_t>(out[i]) * clip[i].a / kOpaque);
    }
}

} // namespace Draw
