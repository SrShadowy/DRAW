#include "canvas.hpp"
#include "canvas_grid_ops.hpp"
#include "../layers/layer_tree.hpp"
#include "../effects/blend_modes.hpp"
#include "../linework/linework_rasterizer.hpp"
#include "../base/ui_text_mark.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

int LookupLayerIndexConst(const std::vector<LayerPtr>& layers,
                          const std::unordered_map<int, size_t>& id_to_index,
                          int id,
                          bool& out_used_fallback) noexcept {
    out_used_fallback = false;
    if (id <= 0) {
        return -1;
    }

    auto it = id_to_index.find(id);
    if (it != id_to_index.end() && it->second < layers.size()) {
        if (layers[it->second] && layers[it->second]->Id() == id) {
            return static_cast<int>(it->second);
        }
    }

    for (size_t i = 0; i < layers.size(); ++i) {
        if (layers[i] && layers[i]->Id() == id) {
            out_used_fallback = true;
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace

Canvas::Canvas(int32_t width, int32_t height, double dpi)
    : width_(width), height_(height), dpi_(dpi) {
    AddLayer(TranslateUiText("Draw::UiText", "Camada 1"));
}

void Canvas::Resize(int32_t new_width, int32_t new_height) noexcept {
    if (new_width >= kMinCanvasDimensionPx && new_width <= kMaxCanvasDimensionPx) {
        width_ = new_width;
    }
    if (new_height >= kMinCanvasDimensionPx && new_height <= kMaxCanvasDimensionPx) {
        height_ = new_height;
    }
}

void Canvas::SetDPI(double dpi) noexcept {
    if (std::isfinite(dpi) && dpi >= kMinCanvasDpi && dpi <= kMaxCanvasDpi) {
        dpi_ = dpi;
    }
}

Status Canvas::Crop(const RectI& crop_rect) noexcept {
    const int32_t new_w = crop_rect.Width();
    const int32_t new_h = crop_rect.Height();
    if (new_w <= 0 || new_h <= 0) {
        return Status::InvalidParam;
    }

    for (auto& layer : layers_) {
        CropLayerMask(*layer, crop_rect.x0, crop_rect.y0, new_w, new_h);
        if (LineworkModel* model = layer->Linework()) {
            // O grid e DERIVADO do modelo: copiar pixels para depois joga-los fora seria desperdicio.
            // Os nos precisam viajar com o recorte, senao a proxima edicao vetorial faria o traco
            // saltar de volta para as coordenadas antigas.
            model->Translate(-crop_rect.x0, -crop_rect.y0);
            RasterizeLineworkInCanvas(*model, layer->Grid(), new_w, new_h);
            layer->BumpRevision();
        } else {
            CropSingleLayerGrid(*layer, crop_rect.x0, crop_rect.y0, new_w, new_h);
        }
    }

    width_ = new_w;
    height_ = new_h;
    selection_.Clear();
    return Status::Success;
}

LayerPtr Canvas::AddLayer(const std::string& name, LayerType type) {
    std::string layer_name = name;
    if (layer_name.empty()) {
        layer_name = (type == LayerType::Folder)
            ? TranslateUiText("Draw::UiText", "Pasta ") + std::to_string(layers_.size() + 1)
            : TranslateUiText("Draw::UiText", "Camada ") + std::to_string(layers_.size() + 1);
    }

    auto layer = std::make_shared<Layer>(std::move(layer_name), type);
    layer->SetId(next_layer_id_++);
    layers_.push_back(layer);
    active_layer_index_ = layers_.size() - 1;
    RebuildIdIndexMap();
    return layer;
}

LayerPtr Canvas::AddFolder(const std::string& name) {
    return AddLayer(name, LayerType::Folder);
}

Status Canvas::InsertLayer(size_t index, LayerPtr layer) noexcept {
    if (!layer) {
        return Status::InvalidParam;
    }
    if (index > layers_.size()) {
        index = layers_.size();
    }
    layers_.insert(layers_.begin() + index, layer);
    active_layer_index_ = index;
    RebuildIdIndexMap();
    return Status::Success;
}

void Canvas::ReplaceLayer(size_t index, LayerPtr layer) noexcept {
    if (index < layers_.size() && layer) {
        layers_[index] = layer;
        RebuildIdIndexMap();
    }
}

Status Canvas::MergeLayerDown(size_t index) noexcept {
    if (index == 0 || index >= layers_.size()) {
        return Status::InvalidParam;
    }

    Layer* src_layer = layers_[index].get();
    Layer* dst_layer = layers_[index - 1].get();
    if (!src_layer || !dst_layer) {
        return Status::InvalidParam;
    }
    // Pasta não tem pixels, e os do Linework são refeitos a partir dos traços: a tinta mesclada neles
    // sumiria. Mesclar a própria pasta soltaria o que tem dentro.
    if (src_layer->Type() == LayerType::Folder || dst_layer->Type() == LayerType::Folder || dst_layer->IsLinework()) {
        return Status::InvalidParam;
    }

    // F25: o que cada máscara esconde não entra na mescla, e a camada que sobra fica sem máscara
    // (senão a de baixo esconderia também o que veio de cima).
    BakeLayerMask(*src_layer);
    BakeLayerMask(*dst_layer);
    // A cor e a opacidade da de baixo são só dela: na camada que sobra, valeriam também para a de cima.
    BakeLayerLook(*dst_layer);
    src_layer->Grid().ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& tile) {
        BlendLayerTileDown(*src_layer, *dst_layer, width_, height_, tx, ty, tile);
    });

    layers_.erase(layers_.begin() + index);
    active_layer_index_ = index - 1;
    RebuildIdIndexMap();
    return Status::Success;
}

Status Canvas::RemoveLayer(size_t index) noexcept {
    if (layers_.size() <= 1 || index >= layers_.size()) {
        return Status::InvalidParam;
    }

    const int folder_id = layers_[index]->Id();
    const bool is_folder = (layers_[index]->Type() == LayerType::Folder);
    layers_.erase(layers_.begin() + index);

    if (is_folder) {
        for (auto& l : layers_) {
            if (l->ParentFolderId() == folder_id) {
                l->SetParentFolderId(0);
            }
        }
    }
    if (active_layer_index_ >= layers_.size()) {
        active_layer_index_ = layers_.size() - 1;
    }

    RebuildIdIndexMap();
    return Status::Success;
}

void Canvas::ClearLayers() noexcept {
    layers_.clear();
    id_to_index_.clear();
    active_layer_index_ = 0;
    next_layer_id_ = 1;
}

Status Canvas::MoveLayer(size_t from_index, size_t to_index) noexcept {
    if (from_index >= layers_.size() || to_index >= layers_.size()) {
        return Status::InvalidParam;
    }
    if (from_index == to_index) {
        return Status::Success;
    }

    LayerPtr item = layers_[from_index];
    std::vector<LayerPtr> children;
    if (item->Type() == LayerType::Folder) {
        const int folder_id = item->Id();
        for (size_t i = 0; i < layers_.size(); ++i) {
            if (i != from_index && layers_[i]->ParentFolderId() == folder_id) {
                children.push_back(layers_[i]);
            }
        }
    }

    if (children.empty()) {
        layers_.erase(layers_.begin() + from_index);
        layers_.insert(layers_.begin() + to_index, item);
        active_layer_index_ = to_index;
        RebuildIdIndexMap();
        return Status::Success;
    }

    children.push_back(item);
    for (const auto& g : children) {
        auto it = std::find(layers_.begin(), layers_.end(), g);
        if (it != layers_.end()) {
            layers_.erase(it);
        }
    }

    if (to_index > layers_.size()) {
        to_index = layers_.size();
    }

    layers_.insert(layers_.begin() + to_index, children.begin(), children.end());
    active_layer_index_ = to_index + children.size() - 1;
    RebuildIdIndexMap();
    return Status::Success;
}

Status Canvas::SetLayerOrder(const std::vector<int>& ids) noexcept {
    if (ids.size() != layers_.size()) {
        return Status::InvalidParam;
    }
    std::vector<LayerPtr> ordered;
    ordered.reserve(ids.size());
    for (int id : ids) {
        const int idx = FindLayerIndexById(id);
        if (idx < 0 || std::find(ordered.begin(), ordered.end(), layers_[static_cast<size_t>(idx)]) != ordered.end()) {
            return Status::InvalidParam;
        }
        ordered.push_back(layers_[static_cast<size_t>(idx)]);
    }
    const LayerPtr active = GetLayerPtr(active_layer_index_);
    layers_ = std::move(ordered);
    RebuildIdIndexMap();
    const int restored = active ? FindLayerIndexById(active->Id()) : -1;
    active_layer_index_ = (restored >= 0) ? static_cast<size_t>(restored) : 0;
    return Status::Success;
}

Layer* Canvas::GetLayer(size_t index) noexcept {
    return (index < layers_.size()) ? layers_[index].get() : nullptr;
}

const Layer* Canvas::GetLayer(size_t index) const noexcept {
    return (index < layers_.size()) ? layers_[index].get() : nullptr;
}

LayerPtr Canvas::GetLayerPtr(size_t index) const noexcept {
    return (index < layers_.size()) ? layers_[index] : nullptr;
}

void Canvas::RebuildIdIndexMap() noexcept {
    id_to_index_.clear();
    int max_id = 0;
    for (size_t i = 0; i < layers_.size(); ++i) {
        if (layers_[i]) {
            const int id = layers_[i]->Id();
            id_to_index_[id] = i;
            if (id > max_id) {
                max_id = id;
            }
        }
    }
    next_layer_id_ = std::max(next_layer_id_, max_id + 1);
}

Layer* Canvas::FindLayerById(int id) noexcept {
    bool used_fallback = false;
    const int idx = LookupLayerIndexConst(layers_, id_to_index_, id, used_fallback);
    if (idx < 0) {
        return nullptr;
    }
    if (used_fallback) {
        RebuildIdIndexMap();
    }
    return layers_[static_cast<size_t>(idx)].get();
}

const Layer* Canvas::FindLayerById(int id) const noexcept {
    bool used_fallback = false;
    const int idx = LookupLayerIndexConst(layers_, id_to_index_, id, used_fallback);
    return (idx >= 0) ? layers_[static_cast<size_t>(idx)].get() : nullptr;
}

int Canvas::FindLayerIndexById(int id) const noexcept {
    bool used_fallback = false;
    return LookupLayerIndexConst(layers_, id_to_index_, id, used_fallback);
}

void Canvas::SetActiveLayerIndex(size_t index) noexcept {
    if (index < layers_.size()) {
        active_layer_index_ = index;
    }
}

Layer* Canvas::ActiveLayer() noexcept {
    return GetLayer(active_layer_index_);
}

const Layer* Canvas::ActiveLayer() const noexcept {
    return GetLayer(active_layer_index_);
}

size_t Canvas::TotalMemoryBytes() const noexcept {
    size_t total = 0;
    for (const auto& lay : layers_) {
        if (lay) {
            total += lay->Grid().MemoryUsageBytes();
            if (lay->HasMask()) {
                total += lay->MaskGrid().MemoryUsageBytes();
            }
        }
    }
    return total;
}

Color32 Canvas::SampleCompositedPixel(int32_t x, int32_t y) const noexcept {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return paper_color_;
    }

    return SampleScopePixel(nullptr, x, y, paper_color_);
}

Color32 Canvas::SampleScopePixel(const Layer* scope, int32_t x, int32_t y, Color32 result) const noexcept {
    const uint32_t in_tile = static_cast<uint32_t>((y % Tile::SIZE) * Tile::SIZE + x % Tile::SIZE);
    for (const auto& l : layers_) {
        if (!l || l->IsLinework() || NearestComposedFolder(*this, *l) != scope) {
            continue;
        }
        const bool isolated = l->IsolatesContent();
        if (l->Type() == LayerType::Folder && !l->ComposesApart()) {
            continue;
        }
        // F38: o que um grupo oculto esconde não entra na cor lida, e a opacidade dos grupos conta.
        const EffectiveLayerState effective = ResolveCompositeLayerState(*this, *l);
        if (!effective.visible) {
            continue;
        }
        // F25: o que a máscara (da camada ou das pastas em volta) esconde não entra na cor lida.
        const auto hide = [x, y](Color32& p, const Layer& masked) {
            constexpr uint32_t kOpaqueAlpha = 255;
            const uint32_t shown = kOpaqueAlpha - masked.MaskGrid().GetPixel(x, y).a;
            p.a = static_cast<uint8_t>((static_cast<uint32_t>(p.a) * shown) / kOpaqueAlpha);
        };
        const auto hide_all = [&](Color32& p) {
            if (p.a > 0 && l->MaskHides()) {
                hide(p, *l);
            }
            for (const Layer* folder : MaskingFolders(*this, *l)) {
                hide(p, *folder);
            }
        };
        if (l->Type() == LayerType::Folder) {
            Color32 content = SampleScopePixel(l.get(), x, y, Color32::Transparent());
            hide_all(content);
            if (content.a > 0) {
                result = BlendMath::BlendAt(result, content, isolated ? l->Mode() : BlendMode::Normal,
                                            isolated ? effective.opacity : 1.0f, in_tile);
            }
            continue;
        }
        Color32 p = l->Grid().GetPixel(x, y);
        hide_all(p);
        if (p.a > 0) {
            result = BlendMath::BlendAt(result, p, l->Mode(), effective.opacity, in_tile);
        }
    }
    return result;
}

} // namespace Draw
