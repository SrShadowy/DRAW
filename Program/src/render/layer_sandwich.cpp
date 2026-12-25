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

// O modo com que o passo entra na pilha depois de composto sozinho. O limiar de 1 bit e o
// Dissolver já foram decididos ali (não olham para baixo): o que sobra é uma imagem comum.
BlendMode StepMode(const Layer& layer) noexcept {
    const bool plain_folder = layer.Type() == LayerType::Folder && !layer.IsolatesContent();
    if (plain_folder || layer.Mode() == BlendMode::BinaryThreshold || layer.Mode() == BlendMode::Dissolve) {
        return BlendMode::Normal;
    }
    return layer.Mode();
}

bool ClippedBy(const Canvas& canvas, size_t index, const Layer& base) noexcept {
    const Layer* layer = canvas.GetLayer(index);
    return layer && layer->Type() != LayerType::Folder && layer->IsClippingGroup() &&
           RendererDetail::FindClippingBaseLayer(canvas, index) == &base;
}

// Recortada por uma pasta que contém `inner`: riscar `inner` muda o recorte dela.
bool ClippedByFolderOf(const Canvas& canvas, size_t index, const Layer& inner) noexcept {
    const Layer* layer = canvas.GetLayer(index);
    if (!layer || layer->Type() == LayerType::Folder || !layer->IsClippingGroup()) {
        return false;
    }
    const Layer* base = RendererDetail::FindClippingBaseLayer(canvas, index);
    return base && base->Type() == LayerType::Folder && IsInsideFolder(canvas, inner, base->Id());
}

// As duas camadas são do mesmo conjunto de recorte: `middle` é a base, ou outra recortada por ela.
bool SharesClipGroup(const Canvas& canvas, size_t index, const Layer& middle, size_t middle_index) noexcept {
    const Layer* base = RendererDetail::ClipGroupBase(canvas, index);
    return base && (base == &middle || base == RendererDetail::ClipGroupBase(canvas, middle_index));
}

// Junta a camada de cima aos passos. nullptr = coube; senão, por que não.
const char* AddAbove(const Canvas& canvas, const Layer& above, size_t index, const Layer& middle,
                     LayerSandwich& sandwich) {
    if (ClippedByFolderOf(canvas, index, middle)) {
        return "camada recortada pela pasta desta";
    }
    SandwichStep step;
    step.mode = StepMode(above);
    step.clipped_to_layer = SharesClipGroup(canvas, index, middle, sandwich.layer_index);
    step.clipped_index = index;
    if (!step.clipped_to_layer && ClippedBy(canvas, index, middle)) {
        return above.HasBorder() ? "camada com contorno recortada por esta"   // o recorte entra antes do contorno
                                 : "camada recortada por esta fora do conjunto";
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
    if (const Layer* base = RendererDetail::ClipGroupBase(canvas, sandwich.layer_index)) {
        sandwich.in_clip_group = true;
        sandwich.layer_opacity = layer.Opacity();   // a das pastas em volta já está no alfa da base
        for (size_t i = 0; i < sandwich.layer_index; ++i) {
            const Layer* other = canvas.GetLayer(i);
            if (other == base || RendererDetail::ClipGroupBase(canvas, i) == base ||
                (base->Type() == LayerType::Folder && IsInsideFolder(canvas, *other, base->Id()))) {
                sandwich.clip_group_below.push_back(other);
            }
        }
    }
    const bool folders_hide = !sandwich.in_clip_group && !MaskingFolders(canvas, layer).empty();
    sandwich.layer_covered = layer.MaskHides() || folders_hide || (layer.IsClippingGroup() && !sandwich.in_clip_group);
    sandwich.simple = layer.Mode() == BlendMode::Normal && !sandwich.layer_covered && !sandwich.in_clip_group &&
                      !layer.HasLayerColor();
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
    for (const Layer* layer : sandwich.clip_group_below) {
        accepted.erase(layer);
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
    if (!RendererDetail::MakeClipGroupMemberRef(canvas, tx, ty, step.clipped_index, ref)) {
        return false;
    }
    for (int32_t row = 0; row < Tile::SIZE; ++row) {
        BlendLayerRow(ref, out, static_cast<size_t>(row) * Tile::SIZE);
    }
    return true;
}

bool ComposeSandwichClipBase(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty,
                             std::vector<TileRef>& scratch_refs, Color32* out) {
    std::vector<Color32> behind(Tile::PIXEL_COUNT);
    if (!ComposeSandwichBelow(canvas, sandwich, tx, ty, scratch_refs, behind.data())) {
        std::fill(behind.begin(), behind.end(), Color32::Transparent());
    }
    const LayerFilter group_only =
        FilterFor(std::unordered_set<const Layer*>(sandwich.clip_group_below.begin(), sandwich.clip_group_below.end()));
    Renderer::ResolveTileLayers(canvas, tx, ty, scratch_refs, &group_only);
    if (scratch_refs.empty()) {
        return false;
    }
    // Só o conjunto DESTA base: numa pasta, a última referência pode ser um recorte de dentro dela.
    const Layer* base_layer = RendererDetail::ClipGroupBase(canvas, sandwich.layer_index);
    const TileRef& last = scratch_refs.back();
    const bool has_clipped = last.clipped != nullptr && base_layer && last.layer_id == base_layer->Id();
    std::vector<Color32> flat(Tile::PIXEL_COUNT);
    const std::vector<TileRef> base =
        RendererDetail::FlattenClipBase(has_clipped ? *scratch_refs.back().content : scratch_refs, flat.data(), {});
    std::vector<Color32> result = behind;
    for (const TileRef& ref : base) {
        RendererDetail::BlendTileRef(ref, result.data());
    }
    RendererDetail::ComposeClipBase(base, behind.data(), result.data(), out, {});
    if (!has_clipped) {
        return true;
    }
    std::vector<uint8_t> coverage(Tile::PIXEL_COUNT);
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        coverage[i] = out[i].a;
        out[i].a = static_cast<uint8_t>(kOpaque);
    }
    for (const TileRef& ref : *scratch_refs.back().clipped) {
        RendererDetail::BlendTileRef(ref, out);
    }
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        out[i].a = coverage[i];
    }
    return true;
}

void ComposeSandwichCover(const Canvas& canvas, const LayerSandwich& sandwich, int32_t tx, int32_t ty, uint8_t* out) {
    std::fill_n(out, Tile::PIXEL_COUNT, static_cast<uint8_t>(kOpaque));
    const Layer& layer = *canvas.GetLayer(sandwich.layer_index);
    const auto hide = [&](const Layer& masked) {
        const Tile* mask = masked.MaskGrid().GetTile(tx, ty);
        for (size_t i = 0; mask && i < Tile::PIXEL_COUNT; ++i) {
            out[i] = static_cast<uint8_t>(static_cast<uint32_t>(out[i]) * (kOpaque - mask->Data()[i].a) / kOpaque);
        }
    };
    if (layer.MaskHides()) {
        hide(layer);
    }
    if (!sandwich.in_clip_group) {   // no conjunto, a das pastas em volta já está no alfa da base
        for (const Layer* folder : MaskingFolders(canvas, layer)) {
            hide(*folder);
        }
    }
    if (!layer.IsClippingGroup() || sandwich.in_clip_group) {
        return;
    }
    const Layer* base = RendererDetail::FindClippingBaseLayer(canvas, sandwich.layer_index);
    const Color32* clip = nullptr;
    std::vector<Color32> folder_pixels;
    if (base && base->Type() == LayerType::Folder) {
        TileRef by_folder{};
        if (RendererDetail::ClipToFolder(canvas, tx, ty, *base, by_folder)) {
            folder_pixels.assign(Tile::PIXEL_COUNT, Color32::Transparent());
            for (const TileRef& ref : *by_folder.clip_content) {
                RendererDetail::BlendTileRef(ref, folder_pixels.data());
            }
            clip = folder_pixels.data();
        }
    } else if (const Tile* base_tile = base ? base->Grid().GetTile(tx, ty) : nullptr) {
        clip = base_tile->Data();
    }
    if (!clip) {   // sem base no ladrilho a camada recortada não aparece
        std::fill_n(out, Tile::PIXEL_COUNT, uint8_t{});
        return;
    }
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        out[i] = static_cast<uint8_t>(static_cast<uint32_t>(out[i]) * clip[i].a / kOpaque);
    }
}

} // namespace Draw
