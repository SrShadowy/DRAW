// Arvore de camadas do Draw Coop (F14/C3a, ficha 16 §6c): captura, aplicacao e diferenca.

#include "coop_layer_tree.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace Draw::Coop {

namespace {

// Peso de quem NAO pode andar na subsequencia mantida: troca de vizinhas nunca vira "mover a
// camada do outro" se der para descrever como "mover a minha".
size_t StayWeight(size_t layer_count) {
    return layer_count + 1;
}

bool CoherentTree(const LayerTree& tree) {
    if (tree.empty() || tree.size() > kMaxTreeLayers) {
        return false;
    }
    std::map<int32_t, const LayerNode*> by_id;
    for (const LayerNode& n : tree) {
        if (n.id <= 0 || IsMaskPlane(n.id) || !by_id.emplace(n.id, &n).second) {
            return false;
        }
    }
    for (const LayerNode& n : tree) {
        // Sobe pelas pastas: pai inexistente, pai que nao e pasta ou ciclo = incoerente.
        int32_t parent = n.parent;
        for (size_t depth = 0; parent != kRootFolderId; ++depth) {
            const auto it = by_id.find(parent);
            if (depth >= tree.size() || it == by_id.end() || it->second->type != LayerType::Folder ||
                parent == n.id) {
                return false;
            }
            parent = it->second->parent;
        }
    }
    return true;
}

// Atualiza so o que difere (setters de aparencia avancam a revisao e refazem miniaturas).
bool UpdateLayer(Layer& layer, const LayerNode& n) {
    const LayerNode current = CaptureNode(layer);
    if (current == n) {
        return false;
    }
    if (current.name != n.name) {
        layer.SetName(n.name);
    }
    if (current.parent != n.parent) {
        layer.SetParentFolderId(n.parent);
    }
    if (current.opacity != n.opacity) {
        layer.SetOpacity(n.opacity);
    }
    if (current.blend != n.blend) {
        layer.SetBlendMode(n.blend);
    }
    if (current.isolated != n.isolated) {
        layer.SetIsolated(n.isolated);
    }
    if (current.visible != n.visible) {
        layer.SetVisible(n.visible);
    }
    if (current.clipping != n.clipping) {
        layer.SetClippingGroup(n.clipping);
    }
    if (current.lock_alpha != n.lock_alpha) {
        layer.SetLockTransparency(n.lock_alpha);
    }
    if (current.locked != n.locked) {
        layer.SetLocked(n.locked);
    }
    if (current.reference != n.reference) {
        layer.SetReference(n.reference);
    }
    if (current.color_enabled != n.color_enabled) {
        layer.SetLayerColorEnabled(n.color_enabled);
    }
    if (current.color != n.color) {
        layer.SetLayerColor(n.color);
    }
    if (current.sub_color != n.sub_color) {
        layer.SetSubColor(n.sub_color);
    }
    if (current.color_tag != n.color_tag) {
        layer.SetColorTag(n.color_tag);
    }
    if (current.border != n.border) {
        layer.SetBorder(n.border);
    }
    return true;
}

// Indices (em `after`) das camadas comuns que ficam paradas: subsequencia de maior peso cuja
// ordem em `before` e crescente.
std::set<int32_t> KeptInPlace(const LayerTree& before, const LayerTree& after, const CanEditFn& can_edit) {
    std::map<int32_t, size_t> before_pos;
    for (size_t i = 0; i < before.size(); ++i) {
        before_pos[before[i].id] = i;
    }
    std::vector<int32_t> ids;
    std::vector<size_t> pos;
    for (const LayerNode& n : after) {
        const auto it = before_pos.find(n.id);
        if (it != before_pos.end()) {
            ids.push_back(n.id);
            pos.push_back(it->second);
        }
    }
    const size_t heavy = StayWeight(after.size());
    std::vector<size_t> best(ids.size(), 0);
    std::vector<int> prev(ids.size(), -1);
    for (size_t i = 0; i < ids.size(); ++i) {
        const size_t weight = can_edit(ids[i]) ? 1 : heavy;
        best[i] = weight;
        for (size_t j = 0; j < i; ++j) {
            if (pos[j] < pos[i] && best[j] + weight > best[i]) {
                best[i] = best[j] + weight;
                prev[i] = static_cast<int>(j);
            }
        }
    }
    std::set<int32_t> kept;
    if (ids.empty()) {
        return kept;
    }
    int at = static_cast<int>(std::max_element(best.begin(), best.end()) - best.begin());
    for (; at >= 0; at = prev[static_cast<size_t>(at)]) {
        kept.insert(ids[static_cast<size_t>(at)]);
    }
    return kept;
}

uint16_t ChangedFields(const LayerNode& a, const LayerNode& b) {
    uint16_t f = 0;
    f |= (a.parent != b.parent) ? kEditParent : 0;
    f |= (a.name != b.name) ? kEditName : 0;
    f |= (a.opacity != b.opacity) ? kEditOpacity : 0;
    f |= (a.blend != b.blend || a.isolated != b.isolated) ? kEditBlend : 0;
    f |= (a.visible != b.visible) ? kEditVisible : 0;
    f |= (a.clipping != b.clipping) ? kEditClipping : 0;
    f |= (a.lock_alpha != b.lock_alpha) ? kEditLockAlpha : 0;
    f |= (a.locked != b.locked) ? kEditLocked : 0;
    f |= (a.reference != b.reference) ? kEditReference : 0;
    const bool color_changed = a.color_enabled != b.color_enabled || a.color != b.color ||
                               a.sub_color != b.sub_color;
    f |= color_changed ? kEditColor : 0;
    f |= (a.color_tag != b.color_tag) ? kEditColorTag : 0;
    f |= (a.border != b.border) ? kEditBorder : 0;
    return f;
}

} // namespace

LayerNode CaptureNode(const Layer& layer) {
    LayerNode n;
    n.id = layer.Id();
    n.type = layer.Type();
    n.parent = layer.ParentFolderId();
    n.name = layer.Name();
    n.opacity = layer.Opacity();
    n.blend = layer.Mode();
    n.isolated = layer.IsolatesContent();
    n.visible = layer.IsVisible();
    n.clipping = layer.IsClippingGroup();
    n.lock_alpha = layer.IsLockTransparency();
    n.locked = layer.IsLocked();
    n.reference = layer.IsReference();
    n.color_enabled = layer.HasLayerColor();
    n.color = layer.LayerColor();
    n.sub_color = layer.SubColor();
    n.color_tag = layer.ColorTag();
    n.border = layer.Border();
    return n;
}

LayerTree CaptureTree(const Canvas& canvas) {
    LayerTree tree;
    tree.reserve(canvas.LayerCount());
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        if (const Layer* layer = canvas.GetLayer(i)) {
            tree.push_back(CaptureNode(*layer));
        }
    }
    return tree;
}

bool ApplyTree(Canvas& canvas, const LayerTree& tree, bool* changed) {
    bool any = false;
    if (!CoherentTree(tree)) {
        return false;
    }
    const Layer* active = canvas.ActiveLayer();
    const int active_id = active ? active->Id() : -1;
    std::vector<int32_t> old_order;
    for (const LayerNode& n : CaptureTree(canvas)) {
        old_order.push_back(n.id);
    }
    std::set<int32_t> wanted;
    for (const LayerNode& n : tree) {
        wanted.insert(n.id);
        const int idx = canvas.FindLayerIndexById(n.id);
        if (idx >= 0 && canvas.GetLayer(static_cast<size_t>(idx))->Type() == n.type) {
            continue;
        }
        auto layer = std::make_shared<Layer>(n.name, n.type);
        layer->SetId(n.id);
        canvas.EnsureNextLayerIdGreaterThan(n.id);
        if (idx >= 0) {
            canvas.ReplaceLayer(static_cast<size_t>(idx), layer);   // mesmo id, outro tipo
        } else {
            canvas.InsertLayer(canvas.LayerCount(), layer);
        }
        any = true;
    }
    for (size_t i = canvas.LayerCount(); i-- > 0;) {
        if (wanted.count(canvas.GetLayer(i)->Id()) == 0) {
            canvas.RemoveLayer(i);
            any = true;
        }
    }
    std::vector<int> order;
    order.reserve(tree.size());
    for (const LayerNode& n : tree) {
        order.push_back(n.id);
    }
    if (canvas.SetLayerOrder(order) != Status::Success) {
        return false;
    }
    any = any || order != std::vector<int>(old_order.begin(), old_order.end());
    for (size_t i = 0; i < tree.size(); ++i) {
        any = UpdateLayer(*canvas.GetLayer(i), tree[i]) || any;
    }
    const int restored = canvas.FindLayerIndexById(active_id);
    if (restored >= 0) {
        canvas.SetActiveLayerIndex(static_cast<size_t>(restored));
    }
    if (changed) {
        *changed = any;
    }
    return true;
}

LayerEditRequestMsg DiffTree(const LayerTree& before, const LayerTree& after, const CanEditFn& can_edit) {
    std::map<int32_t, const LayerNode*> old_by_id;
    for (const LayerNode& n : before) {
        old_by_id[n.id] = &n;
    }
    std::set<int32_t> new_folders;
    for (const LayerNode& n : after) {
        if (old_by_id.count(n.id) == 0 && n.type == LayerType::Folder) {
            new_folders.insert(n.id);
        }
    }
    // Pasta nova ganha id provisorio negativo; o Host aloca o definitivo.
    const auto wire_id = [&new_folders](int32_t id) { return new_folders.count(id) ? -id : id; };

    LayerEditRequestMsg request;
    std::set<int32_t> in_after;
    for (const LayerNode& n : after) {
        in_after.insert(n.id);
    }
    for (const LayerNode& n : before) {
        if (in_after.count(n.id) == 0) {
            LayerEdit remove;
            remove.id = n.id;
            remove.fields = kEditRemove;
            remove.value = n;
            request.edits.push_back(remove);
        }
    }
    const std::set<int32_t> kept = KeptInPlace(before, after, can_edit);
    int32_t below = kRootFolderId;   // vizinha de baixo que o Host conhece
    for (const LayerNode& n : after) {
        const auto old = old_by_id.find(n.id);
        const bool is_new = new_folders.count(n.id) != 0;
        if (old == old_by_id.end() && !is_new) {
            continue;   // camada nova que nao e pasta: so o Host cria (pedido proprio)
        }
        LayerEdit edit;
        edit.id = wire_id(n.id);
        edit.value = n;
        edit.value.parent = wire_id(n.parent);
        edit.fields = is_new ? static_cast<uint16_t>(kEditAllFields & ~kEditRemove)
                             : ChangedFields(*old->second, n);
        if (is_new || kept.count(n.id) == 0) {
            edit.fields |= kEditPlace;
            edit.below_id = below;
        }
        if (edit.fields != 0) {
            request.edits.push_back(edit);
        }
        below = wire_id(n.id);
    }
    return request;
}

} // namespace Draw::Coop
