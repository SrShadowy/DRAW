// Pedidos de estrutura de camadas (F14/C3a, ficha 16 §6b/§6c): validacao e aplicacao.
// Separado de coop_layer_tree.cpp (teto G5). A validacao olha o RESULTADO: a ordem relativa das
// camadas que o pedinte nao pode mover tem de ficar igual, qualquer que seja a descricao do pedido.

#include "coop_layer_tree.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace Draw::Coop {

namespace {

constexpr uint16_t kEditProperties = kEditName | kEditOpacity | kEditBlend | kEditVisible |
                                     kEditClipping | kEditLockAlpha | kEditLocked | kEditColor |
                                     kEditColorTag | kEditReference | kEditBorder;

// Ordem final (ids, de baixo para cima) depois de remover, criar e reposicionar. Ids provisorios
// (< 0) das pastas novas entram como estao. nullopt = `below_id` desconhecido.
std::optional<std::vector<int32_t>> SimulateOrder(const Canvas& canvas, const LayerEditRequestMsg& request) {
    std::vector<int32_t> order;
    for (const LayerNode& n : CaptureTree(canvas)) {
        order.push_back(n.id);
    }
    for (const LayerEdit& e : request.edits) {
        if (e.fields & kEditRemove) {
            order.erase(std::remove(order.begin(), order.end(), e.id), order.end());
        } else if (e.fields & kEditNewFolder) {
            order.push_back(e.id);
        }
    }
    for (const LayerEdit& e : request.edits) {
        if ((e.fields & kEditPlace) == 0) {
            continue;
        }
        order.erase(std::remove(order.begin(), order.end(), e.id), order.end());
        auto at = order.begin();
        if (e.below_id != kRootFolderId) {
            at = std::find(order.begin(), order.end(), e.below_id);
            if (at == order.end()) {
                return std::nullopt;
            }
            ++at;
        }
        order.insert(at, e.id);
    }
    return order;
}

// Pode mover = pode editar, ou esta dentro de uma pasta que pode mover (as filhas andam com ela).
bool Movable(const Canvas& canvas, int32_t id, const CanEditFn& can_edit) {
    for (size_t depth = 0; id != kRootFolderId && depth <= canvas.LayerCount(); ++depth) {
        if (can_edit(id)) {
            return true;
        }
        const Layer* layer = canvas.FindLayerById(id);
        if (!layer) {
            return false;
        }
        id = layer->ParentFolderId();
    }
    return false;
}

bool ValidEdit(const Canvas& canvas, const LayerEdit& e, const std::set<int32_t>& new_ids,
               const std::set<int32_t>& removed, const CanEditFn& can_edit, bool can_create) {
    if (e.fields & kEditNewFolder) {
        return can_create && e.id < 0 && e.value.type == LayerType::Folder && (e.fields & kEditRemove) == 0;
    }
    const Layer* layer = canvas.FindLayerById(e.id);
    if (e.id <= 0 || !layer) {
        return false;
    }
    if ((e.fields & (kEditProperties | kEditParent | kEditRemove)) != 0 && !can_edit(e.id)) {
        return false;
    }
    if (e.fields & kEditRemove) {
        // Filhas diretas vao para a raiz ao remover a pasta: mexe nelas, entao precisa poder.
        for (size_t i = 0; i < canvas.LayerCount(); ++i) {
            const Layer* child = canvas.GetLayer(i);
            if (child->ParentFolderId() == e.id && removed.count(child->Id()) == 0 && !can_edit(child->Id())) {
                return false;
            }
        }
    }
    if (e.fields & kEditParent) {
        const int32_t parent = e.value.parent;
        const Layer* folder = canvas.FindLayerById(parent);
        const bool existing_folder = folder && folder->Type() == LayerType::Folder && removed.count(parent) == 0;
        if (parent != kRootFolderId && !existing_folder && new_ids.count(parent) == 0) {
            return false;
        }
    }
    return true;
}

// Sem ciclo: subir pelas pastas a partir de cada camada termina na raiz.
bool AcyclicParents(const Canvas& canvas, const LayerEditRequestMsg& request) {
    std::map<int32_t, int32_t> parent;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        parent[canvas.GetLayer(i)->Id()] = canvas.GetLayer(i)->ParentFolderId();
    }
    for (const LayerEdit& e : request.edits) {
        if (e.fields & (kEditParent | kEditNewFolder)) {
            parent[e.id] = e.value.parent;
        }
    }
    for (const auto& [id, p] : parent) {
        int32_t at = p;
        for (size_t depth = 0; at != kRootFolderId; ++depth) {
            const auto it = parent.find(at);
            if (depth > parent.size() || at == id || it == parent.end()) {
                return false;
            }
            at = it->second;
        }
    }
    return true;
}

} // namespace

std::optional<RejectedReason> ValidateLayerEdits(const Canvas& canvas, const LayerEditRequestMsg& request,
                                                 const CanEditFn& can_edit, bool can_create) {
    std::set<int32_t> new_ids;
    std::set<int32_t> removed;
    std::set<int32_t> seen;
    for (const LayerEdit& e : request.edits) {
        if (!seen.insert(e.id).second) {
            return RejectedReason::Invalid;   // uma mudanca por camada
        }
        if (e.fields & kEditNewFolder) {
            new_ids.insert(e.id);
        }
        if (e.fields & kEditRemove) {
            removed.insert(e.id);
        }
    }
    for (const LayerEdit& e : request.edits) {
        if (!canvas.FindLayerById(e.id) && (e.fields & kEditNewFolder) == 0) {
            return RejectedReason::NoSuchLayer;
        }
        if (!ValidEdit(canvas, e, new_ids, removed, can_edit, can_create)) {
            return RejectedReason::NotAllowed;
        }
    }
    const auto order = SimulateOrder(canvas, request);
    if (!order || order->empty() || !AcyclicParents(canvas, request)) {
        return RejectedReason::Invalid;
    }
    // Quem nao pode mover continua na mesma ordem relativa (o resto pode ter andado em volta).
    std::vector<int32_t> fixed_before;
    std::vector<int32_t> fixed_after;
    for (const LayerNode& n : CaptureTree(canvas)) {
        if (removed.count(n.id) == 0 && !Movable(canvas, n.id, can_edit)) {
            fixed_before.push_back(n.id);
        }
    }
    for (int32_t id : *order) {
        if (id > 0 && !Movable(canvas, id, can_edit)) {
            fixed_after.push_back(id);
        }
    }
    if (fixed_before != fixed_after) {
        return RejectedReason::NotAllowed;
    }
    return std::nullopt;
}

std::vector<int32_t> ApplyLayerEdits(Canvas& canvas, const LayerEditRequestMsg& request,
                                     const std::function<int32_t()>& allocate_id) {
    const Layer* active = canvas.ActiveLayer();
    const int active_id = active ? active->Id() : -1;
    std::vector<int32_t> order = SimulateOrder(canvas, request).value_or(std::vector<int32_t>{});
    std::map<int32_t, int32_t> real;   // provisorio -> definitivo
    std::vector<int32_t> created;
    for (const LayerEdit& e : request.edits) {
        if (e.fields & kEditNewFolder) {
            auto folder = std::make_shared<Layer>(e.value.name, LayerType::Folder);
            folder->SetId(allocate_id());
            real[e.id] = folder->Id();
            created.push_back(folder->Id());
            canvas.InsertLayer(canvas.LayerCount(), folder);
        }
    }
    const auto resolve = [&real](int32_t id) {
        const auto it = real.find(id);
        return (it == real.end()) ? id : it->second;
    };
    for (const LayerEdit& e : request.edits) {
        const int idx = canvas.FindLayerIndexById(e.id);
        if ((e.fields & kEditRemove) && idx >= 0) {
            canvas.RemoveLayer(static_cast<size_t>(idx));
        }
    }
    std::vector<int> final_order;
    for (int32_t id : order) {
        final_order.push_back(resolve(id));
    }
    canvas.SetLayerOrder(final_order);
    // Estado desejado inteiro, aplicado de uma vez: estados intermediarios poderiam ter ciclo.
    LayerTree desired = CaptureTree(canvas);
    for (const LayerEdit& e : request.edits) {
        const auto node = std::find_if(desired.begin(), desired.end(),
                                       [&](const LayerNode& n) { return n.id == resolve(e.id); });
        if (node == desired.end() || (e.fields & kEditRemove)) {
            continue;
        }
        LayerNode& w = *node;
        const LayerNode& v = e.value;
        w.parent = (e.fields & (kEditParent | kEditNewFolder)) ? resolve(v.parent) : w.parent;
        w.name = (e.fields & kEditName) ? v.name : w.name;
        w.opacity = (e.fields & kEditOpacity) ? v.opacity : w.opacity;
        if (e.fields & kEditBlend) {
            w.blend = v.blend;
            w.isolated = v.isolated && w.type == LayerType::Folder;
        }
        w.visible = (e.fields & kEditVisible) ? v.visible : w.visible;
        w.clipping = (e.fields & kEditClipping) ? v.clipping : w.clipping;
        w.lock_alpha = (e.fields & kEditLockAlpha) ? v.lock_alpha : w.lock_alpha;
        w.locked = (e.fields & kEditLocked) ? v.locked : w.locked;
        w.reference = (e.fields & kEditReference) ? v.reference : w.reference;
        if (e.fields & kEditColor) {
            w.color_enabled = v.color_enabled;
            w.color = v.color;
            w.sub_color = v.sub_color;
        }
        w.color_tag = (e.fields & kEditColorTag) ? v.color_tag : w.color_tag;
        if (e.fields & kEditBorder) {
            w.border = v.border;
        }
    }
    ApplyTree(canvas, desired);
    const int restored = canvas.FindLayerIndexById(active_id);
    if (restored >= 0) {
        canvas.SetActiveLayerIndex(static_cast<size_t>(restored));
    }
    return created;
}

} // namespace Draw::Coop
