#include "renderer_layer_ref.hpp"
#include "scratch_tile.hpp"
#include "../core/effects/blend_modes.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <cmath>
#include <memory>

// Camadas recortadas. A base e as recortadas por cima dela formam um conjunto: as recortadas pintam
// sobre a base como se ela fosse opaca, e o resultado entra na pilha com a transparência da base. Onde
// a base é opaca, é o mesmo que misturar cada uma direto na pilha.

namespace Draw {

namespace {

constexpr uint8_t kOpaque = 255;

// `layer`, ou a pasta em volta dela, que é irmã de quem tem a pasta-mãe `parent_id`. nullptr = nenhuma.
const Layer* SiblingUnder(const Canvas& canvas, const Layer& layer, int parent_id) noexcept {
    const Layer* node = &layer;
    // O teto é só contra um ciclo de pastas vindo de arquivo malformado.
    for (size_t depth = 0; node && depth <= canvas.LayerCount(); ++depth) {
        if (node->ParentFolderId() == parent_id) {
            return node;
        }
        node = canvas.FindLayerById(node->ParentFolderId());
    }
    return nullptr;
}

// A cor que falta para `over`, de alfa `alpha`, dar `result` por cima de `behind` (a base em várias
// camadas de uma pasta comum, que já se misturou na pilha).
Color32 Unblend(Color32 result, Color32 behind, uint8_t alpha) noexcept {
    const float a = static_cast<float>(alpha) / kOpaque;
    const auto channel = [&](uint8_t r, uint8_t b) {
        const float mixed = static_cast<float>(r) * result.a - static_cast<float>(b) * behind.a * (1.0f - a);
        return static_cast<uint8_t>(std::clamp(std::lround(mixed / (a * kOpaque)), 0L, static_cast<long>(kOpaque)));
    };
    return Color32(channel(result.r, behind.r), channel(result.g, behind.g), channel(result.b, behind.b), kOpaque);
}

// A referência é da base, ou de algo dentro dela quando a base é uma pasta comum.
bool BelongsTo(const Canvas& canvas, const TileRef& ref, const Layer& base) noexcept {
    if (ref.layer_id == base.Id()) {
        return true;
    }
    const Layer* layer = base.Type() == LayerType::Folder ? canvas.FindLayerById(ref.layer_id) : nullptr;
    return layer && IsInsideFolder(canvas, *layer, base.Id());
}

} // namespace

namespace RendererDetail {

const Layer* FindClippingBaseLayer(const Canvas& canvas, size_t layer_idx) noexcept {
    const Layer* clipped = canvas.GetLayer(layer_idx);
    for (size_t b = layer_idx; clipped && b > 0; --b) {
        const Layer* cand = canvas.GetLayer(b - 1);
        if (cand && !cand->IsClippingGroup() && cand->Type() != LayerType::Folder) {
            const Layer* sibling = SiblingUnder(canvas, *cand, clipped->ParentFolderId());
            // Agrupar camadas separadas pode deixar a pasta acima da recortada: aí ela não é base.
            const bool below = sibling && (sibling == cand || static_cast<size_t>(canvas.FindLayerIndexById(
                                                                  sibling->Id())) < layer_idx);
            return below ? sibling : cand;   // sem nada abaixo na própria pasta: a camada de fora
        }
    }
    return nullptr;
}

const Layer* ClipGroupBase(const Canvas& canvas, size_t layer_idx) noexcept {
    const Layer* layer = canvas.GetLayer(layer_idx);
    if (!layer || layer->Type() == LayerType::Folder || !layer->IsClippingGroup()) {
        return nullptr;
    }
    const Layer* base = FindClippingBaseLayer(canvas, layer_idx);
    const bool base_fits = base && base->IsVisible() && base->ParentFolderId() == layer->ParentFolderId() &&
                           (base->Type() == LayerType::Folder || !base->HasBorder());
    if (!base_fits) {
        return nullptr;
    }
    // O contorno de uma recortada sai para fora da base: ela e as de cima dela ficam fora do conjunto.
    for (size_t i = layer_idx + 1; i-- > 0;) {
        const Layer* between = canvas.GetLayer(i);
        if (!between || between->ParentFolderId() != layer->ParentFolderId() || !between->IsVisible()) {
            continue;
        }
        if (between->Type() == LayerType::Folder || !between->IsClippingGroup()) {
            break;
        }
        if (between->HasBorder()) {
            return nullptr;
        }
    }
    return base;
}

bool ClipGroupAccepted(const Canvas& canvas, const Layer& base, const LayerFilter* accept) {
    if (!accept || base.Type() != LayerType::Folder) {
        return !accept || (*accept)(base);
    }
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (layer && layer->Type() != LayerType::Folder && IsInsideFolder(canvas, *layer, base.Id()) &&
            !(*accept)(*layer)) {
            return false;
        }
    }
    return true;
}

bool MakeClipGroupMemberRef(const Canvas& canvas, int32_t tx, int32_t ty, size_t layer_idx, TileRef& out) noexcept {
    const Layer& layer = *canvas.GetLayer(layer_idx);
    if (!MakeUnclippedLayerRef(canvas, tx, ty, layer_idx, layer, nullptr, out)) {
        return false;
    }
    out.opacity = layer.Opacity();   // a das pastas em volta já está no alfa da base, irmã dela
    out.folder_masks = nullptr;      // e a máscara delas também
    return true;
}

void AddToClipGroup(const Canvas& canvas, const Layer& base, const TileRef& member, std::vector<TileRef>& refs) {
    size_t first = refs.size();
    while (first > 0 && BelongsTo(canvas, refs[first - 1], base)) {
        --first;
    }
    if (first == refs.size()) {
        return;   // a base não desenha nada neste ladrilho
    }
    if (TileRef& last = refs.back(); last.clipped && last.layer_id == base.Id()) {
        last.clipped->push_back(member);
        last.layer_revision = MixContentRevision(last.layer_revision, member);
        last.canvas_layer_idx = member.canvas_layer_idx;
        return;
    }
    TileRef group{};
    auto content = std::make_shared<std::vector<TileRef>>(refs.begin() + static_cast<std::ptrdiff_t>(first), refs.end());
    for (const TileRef& inner : *content) {
        group.layer_revision = MixContentRevision(group.layer_revision, inner);
    }
    refs.resize(first);
    group.layer_revision = MixContentRevision(group.layer_revision, member);
    group.content = std::move(content);
    group.clipped = std::make_shared<std::vector<TileRef>>(1, member);
    group.layer_id = base.Id();
    group.canvas_layer_idx = member.canvas_layer_idx;
    refs.push_back(std::move(group));
}

std::vector<TileRef> FlattenClipBase(const std::vector<TileRef>& base, Color32* pixels, const TileSpan& span) {
    const TileRef& first = base.front();
    if (base.size() == 1) {
        if (!first.content || first.clipped) {
            return base;
        }
        ComposeContent(*first.content, pixels, span);   // pasta isolada
        std::vector<TileRef> flat(1, first);
        flat.front().content = nullptr;
        flat.front().pixels = pixels;
        return flat;
    }
    const auto plain = [](const TileRef& ref) { return ref.mode == BlendMode::Normal && !ref.clipped; };
    if (!std::all_of(base.begin(), base.end(), plain)) {
        return base;
    }
    ComposeContent(base, pixels, span);
    std::vector<TileRef> flat(1);
    flat.front().pixels = pixels;
    return flat;
}

void ComposeClipBase(const std::vector<TileRef>& base, const Color32* behind, const Color32* result,
                     Color32* out, const TileSpan& span) {
    ComposeContent(base, out, span);   // cor e alfa do que a base desenha
    const bool single = base.size() == 1;
    const BlendMode mode = base.front().mode;
    if (single && mode == BlendMode::Normal) {
        return;
    }
    for (int32_t row = span.y0; row < span.y1; ++row) {
        const size_t begin = span.RowStart(row);
        for (size_t i = begin; i < begin + span.Width(); ++i) {
            const uint8_t alpha = out[i].a;
            if (alpha == 0) {
                continue;
            }
            if (single) {
                out[i] = BlendMath::Blend(behind[i], Color32(out[i].r, out[i].g, out[i].b, kOpaque), mode, 1.0f);
            } else {
                out[i] = alpha == kOpaque ? result[i] : Unblend(result[i], behind[i], alpha);
            }
            out[i].a = alpha;
        }
    }
}

void BlendClipGroup(const TileRef& group, Color32* accum, const TileSpan& span) {
    ScratchTile behind;
    ScratchTile base;
    ScratchTile painted;
    for (int32_t row = span.y0; row < span.y1; ++row) {
        std::copy_n(accum + span.RowStart(row), span.Width(), behind.Data() + span.RowStart(row));
    }
    ScratchTile flat;
    const std::vector<TileRef> content = FlattenClipBase(*group.content, flat.Data(), span);
    for (const TileRef& ref : content) {
        BlendTileRef(ref, accum, span);
    }
    ComposeClipBase(content, behind.Data(), accum, base.Data(), span);
    for (int32_t row = span.y0; row < span.y1; ++row) {
        const size_t begin = span.RowStart(row);
        for (size_t i = begin; i < begin + span.Width(); ++i) {
            Color32 c = base.Data()[i];
            c.a = kOpaque;
            painted.Data()[i] = c;
        }
    }
    for (const TileRef& ref : *group.clipped) {
        BlendTileRef(ref, painted.Data(), span);
    }
    for (int32_t row = span.y0; row < span.y1; ++row) {
        const size_t begin = span.RowStart(row);
        for (size_t i = begin; i < begin + span.Width(); ++i) {
            const Color32 under = base.Data()[i];
            Color32 top = painted.Data()[i];
            const bool untouched = top.r == under.r && top.g == under.g && top.b == under.b;
            if (under.a == 0 || untouched) {
                continue;   // `accum` já tem a base
            }
            top.a = under.a;
            accum[i] = under.a == kOpaque ? top : BlendMath::Blend(behind.Data()[i], top, BlendMode::Normal, 1.0f);
        }
    }
}

} // namespace RendererDetail

} // namespace Draw
