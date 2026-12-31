// CoopAuthority: estrutura de camadas (F14/C3a, ficha 16 §6b/§6c). Separado de
// coop_authority.cpp (teto G5).

#include "coop_authority.hpp"

#include "../core/canvas/canvas_grid_ops.hpp"
#include "../core/layers/layer_tree.hpp"
#include "../core/tiles/sparse_grid.hpp"
#include "../render/layer_merge.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <algorithm>
#include <utility>

namespace Draw::Coop {

namespace {

bool PlainRaster(const Layer* layer) {
    return layer && layer->Type() == LayerType::Raster && !layer->IsLinework();
}

} // namespace

bool CoopAuthority::CanCreate(uint16_t peer) const noexcept {
    return peer == kHostId || (mode_ != RoomMode::HostOnly && !IsSpectator(peer));
}

std::optional<RejectedReason> CoopAuthority::EditLayers(uint16_t peer, const LayerEditRequestMsg& request,
                                                        std::vector<int32_t>& created) {
    created.clear();
    const CanEditFn can_edit = [this, peer](int32_t id) { return CanEdit(peer, id); };
    if (const auto rejection = ValidateLayerEdits(canvas_, request, can_edit, CanCreate(peer))) {
        return rejection;
    }
    const auto folders = std::count_if(request.edits.begin(), request.edits.end(), [](const LayerEdit& e) {
        return (e.fields & kEditNewFolder) != 0;
    });
    if (folders > 0 && !HasRoomFor(peer, static_cast<size_t>(folders))) {
        return RejectedReason::Invalid;
    }
    created = ApplyLayerEdits(canvas_, request, [this]() { return canvas_.NextLayerId(); });
    for (int32_t id : created) {
        owners_[id] = peer;   // pasta tem dono = quem criou (§6c)
    }
    return std::nullopt;
}

std::optional<CommitResult> CoopAuthority::MergeDown(uint16_t peer, uint32_t client_ref, int32_t layer_id,
                                                     std::optional<RejectedReason>& rejection,
                                                     std::optional<CommitResult>* mask_commit) {
    rejection.reset();
    const int idx = canvas_.FindLayerIndexById(layer_id);
    const Layer* upper = canvas_.FindLayerById(layer_id);
    const Layer* lower = (idx > 0) ? canvas_.GetLayer(static_cast<size_t>(idx - 1)) : nullptr;
    if (!PlainRaster(upper) || !PlainRaster(lower)) {
        rejection = RejectedReason::Invalid;   // pasta/Linework/sem camada embaixo
        return std::nullopt;
    }
    if (!CanEdit(peer, upper->Id()) || !CanEdit(peer, lower->Id())) {
        rejection = RejectedReason::NotAllowed;   // precisa poder editar as duas (§6c)
        return std::nullopt;
    }
    if (IsLayerLocked(canvas_, *upper) || IsLayerLocked(canvas_, *lower)) {
        rejection = RejectedReason::Invalid;   // o painel já recusa; aqui é quem pediu antes de saber da trava
        return std::nullopt;
    }
    // Tiles que mudam na de baixo = onde a de cima tem conteudo, e onde a máscara da de baixo escondia
    // (a mescla a une aos pixels). Com cor ou opacidade na de baixo, que também vão para os pixels, todos.
    std::vector<std::pair<int32_t, int32_t>> tiles;
    upper->Grid().ForEachTileConst([&tiles](int32_t tx, int32_t ty, const Tile&) { tiles.emplace_back(tx, ty); });
    const int32_t lower_id = lower->Id();
    const bool lower_had_mask = lower->HasMask();
    const bool bakes_look = HasLookToBake(*lower);
    std::vector<std::pair<int32_t, int32_t>> mask_tiles;
    std::as_const(*lower).MaskGrid().ForEachTileConst([&](int32_t tx, int32_t ty, const Tile&) {
        mask_tiles.emplace_back(tx, ty);
        if (!bakes_look && !upper->Grid().GetTile(tx, ty) && lower->Grid().GetTile(tx, ty)) {
            tiles.emplace_back(tx, ty);
        }
    });
    if (bakes_look) {
        lower->Grid().ForEachTileConst([&](int32_t tx, int32_t ty, const Tile&) {
            if (!upper->Grid().GetTile(tx, ty)) {
                tiles.emplace_back(tx, ty);
            }
        });
    }
    const Layer* active = canvas_.ActiveLayer();
    const int active_id = (active && active->Id() != layer_id) ? active->Id() : lower_id;
    canvas_.MergeLayerDown(static_cast<size_t>(idx));
    canvas_.SetActiveLayerIndex(static_cast<size_t>(std::max(0, canvas_.FindLayerIndexById(active_id))));
    CommitResult merged = MakeCommit(peer, client_ref, CommitKind::LayerMerge, lower_id, tiles);
    if (lower_had_mask && mask_commit) {
        *mask_commit = MakeCommit(peer, client_ref, CommitKind::LayerMerge, MaskPlaneOf(lower_id), mask_tiles);
        (*mask_commit)->header.mask_state = MaskState::None;
    }
    return merged;
}

std::optional<int32_t> CoopAuthority::Duplicate(uint16_t peer, int32_t layer_id,
                                                std::optional<RejectedReason>& rejection) {
    rejection.reset();
    const int idx = canvas_.FindLayerIndexById(layer_id);
    const Layer* source = canvas_.FindLayerById(layer_id);
    if (!source) {
        rejection = RejectedReason::NoSuchLayer;
        return std::nullopt;
    }
    if (!CanCreate(peer)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    if (!HasRoomFor(peer, 1, source)) {
        rejection = RejectedReason::Invalid;
        return std::nullopt;
    }
    std::shared_ptr<Layer> copy = source->Clone();
    copy->SetId(canvas_.NextLayerId());
    copy->SetName(source->Name() + TranslateUiText("Draw::UiText", " (cópia)"));
    const Layer* active = canvas_.ActiveLayer();
    const int active_id = active ? active->Id() : -1;
    canvas_.InsertLayer(static_cast<size_t>(idx) + 1, copy);
    const int restored = canvas_.FindLayerIndexById(active_id);
    if (restored >= 0) {
        canvas_.SetActiveLayerIndex(static_cast<size_t>(restored));
    }
    owners_[copy->Id()] = peer;   // a copia e de quem duplicou (§6c)
    return copy->Id();
}

std::optional<int32_t> CoopAuthority::MergeShown(uint16_t peer, bool flatten,
                                                 std::optional<RejectedReason>& rejection) {
    rejection.reset();
    const MergeScope scope = flatten ? MergeScope::Flatten : MergeScope::Visible;
    if (!CanCreate(peer)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    const std::vector<int> consumed = MergeConsumedLayerIds(canvas_, scope);
    for (const int id : consumed) {
        if (!CanEdit(peer, id)) {
            rejection = RejectedReason::NotAllowed;   // camada de outro participante sairia
            return std::nullopt;
        }
    }
    const Layer* active = canvas_.ActiveLayer();
    const int active_id = active ? active->Id() : -1;
    if (!MergeLayers(canvas_, nullptr, scope)) {
        rejection = RejectedReason::Invalid;   // nada para juntar
        return std::nullopt;
    }
    const int32_t merged_id = canvas_.ActiveLayer()->Id();
    // A camada ativa do anfitrião só muda se foi ele quem pediu (ou se a dele saiu).
    const int restored = canvas_.FindLayerIndexById(active_id);
    if (peer != kHostId && restored >= 0) {
        canvas_.SetActiveLayerIndex(static_cast<size_t>(restored));
    }
    for (const int id : consumed) {
        owners_.erase(id);
    }
    owners_[merged_id] = peer;
    return merged_id;
}

CommitResult CoopAuthority::ContentCommit(uint16_t author, uint32_t client_ref, CommitKind kind, int32_t layer_id) {
    std::vector<std::pair<int32_t, int32_t>> tiles;
    const Layer* layer = FindPlaneLayer(std::as_const(canvas_), layer_id);
    if (layer) {
        PlaneGrid(*layer, layer_id).ForEachTileConst([&tiles](int32_t tx, int32_t ty, const Tile&) {
            tiles.emplace_back(tx, ty);
        });
    }
    CommitResult result = MakeCommit(author, client_ref, kind, layer_id, tiles);
    if (layer && IsMaskPlane(layer_id)) {
        result.header.mask_state = MaskStateOf(*layer);
    }
    return result;
}

void CoopAuthority::CloseRemoteStrokes() {
    while (!strokes_.empty()) {
        const auto& [peer, stroke] = *strokes_.begin();
        (void)EndRemoteStroke(peer, stroke.client_ref);   // tira o traço de `strokes_`
    }
}

void CoopAuthority::RestartDocument() {
    versions_.clear();
    last_commit_seq_.clear();
    author_runs_.clear();
    undo_history_.clear();
    redo_history_.clear();
    (void)NextSeq();   // a mudança ocupa um lugar na ordem da sala
    NoteDocumentSent();
}

} // namespace Draw::Coop
