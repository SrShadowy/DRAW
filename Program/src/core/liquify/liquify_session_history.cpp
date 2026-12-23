// LiquifySession — o passo de desfazer da sessão: um item por camada, com os ladrilhos de antes
// (o original guardado) e de depois, só onde algo mudou. Separado de liquify_session.cpp por assunto.
#include "liquify_session.hpp"
#include <algorithm>
#include <cstring>
#include <memory>

namespace Draw {

namespace {

[[nodiscard]] TilePtr SharedTileOf(const SparseGrid& grid, uint64_t key) {
    const auto it = grid.Tiles().find(key);
    return (it == grid.Tiles().end()) ? nullptr : it->second;
}

[[nodiscard]] bool SamePixels(const Tile& a, const Tile& b) noexcept {
    return std::memcmp(a.Data(), b.Data(), Tile::BYTE_SIZE) == 0;
}

// O ladrilho de depois lido da camada. Ladrilho que ficou todo transparente sai da grade (I4) e
// conta como ausente.
[[nodiscard]] TilePtr TakeLiveTile(SparseGrid& live, uint64_t key) {
    const int32_t tx = SparseGrid::KeyToTileX(key);
    const int32_t ty = SparseGrid::KeyToTileY(key);
    const Tile* current = static_cast<const SparseGrid&>(live).GetTile(tx, ty);
    if (!current) {
        return nullptr;
    }
    if (current->IsCompletelyTransparent()) {
        live.RemoveTile(tx, ty);
        return nullptr;
    }
    return std::make_shared<Tile>(*current);
}

[[nodiscard]] bool HasTiles(const HistoryItem& item) noexcept {
    return !item.old_tiles.empty() || !item.old_mask_tiles.empty() || !item.old_wet_tiles.empty();
}

} // namespace

void LiquifySession::AppendPlane(const Target& target, Plane plane, Layer* live, uint64_t key,
                                 HistoryItem& item) const {
    const SparseGrid& original = OriginalOf(target, plane);
    const TilePtr before = SharedTileOf(original, key);
    TilePtr after;
    if (live) {
        after = TakeLiveTile(LiveOf(*live, plane), key);
    } else {
        auto drawn = std::make_shared<Tile>();
        const bool has_pixels = WarpLiquifyTile(original, field_, SparseGrid::KeyToTileX(key),
                                                SparseGrid::KeyToTileY(key), OptionsFor(target, plane), *drawn);
        after = has_pixels ? drawn : nullptr;
    }
    if (!before && !after) {
        return;
    }
    if (before && after && SamePixels(*before, *after)) {
        return;
    }
    switch (plane) {
        case Plane::Color:
            item.old_tiles.emplace_back(key, before);
            item.new_tiles.emplace_back(key, after);
            break;
        case Plane::Mask:
            item.old_mask_tiles.emplace_back(key, before);
            item.new_mask_tiles.emplace_back(key, after);
            break;
        case Plane::Wet:
            item.old_wet_tiles.emplace_back(key, before);
            item.new_wet_tiles.emplace_back(key, after);
            break;
    }
}

HistoryItem LiquifySession::BuildPart(const Target& target, Layer* live,
                                      const std::vector<uint64_t>& keys) const {
    HistoryItem item;
    item.type = HistoryType::TileChange;
    item.description = kLiquifyHistoryName;
    item.layer_id = target.layer_id;
    for (const uint64_t key : keys) {
        for (const Plane plane : {Plane::Color, Plane::Mask, Plane::Wet}) {
            if (HasPlane(target, plane)) {
                AppendPlane(target, plane, live, key, item);
            }
        }
    }
    return item;
}

// Fecha a sessão e empilha as partes como um passo. A sessão fecha ANTES de empilhar: se o aviso
// do histórico voltar aqui, já não há o que gravar.
bool LiquifySession::PushParts(HistoryManager& history, std::vector<HistoryItem> parts,
                               std::vector<LiquifyLayerChange>* changes) {
    if (changes) {
        for (const HistoryItem& part : parts) {
            if (part.old_tiles.empty() && part.old_mask_tiles.empty()) {
                continue;
            }
            LiquifyLayerChange change;
            change.layer_id = part.layer_id;
            change.old_tiles.insert(part.old_tiles.begin(), part.old_tiles.end());
            change.old_mask_tiles.insert(part.old_mask_tiles.begin(), part.old_mask_tiles.end());
            changes->push_back(std::move(change));
        }
    }
    const bool changed = !parts.empty();
    Close();
    history.PushCompound(kLiquifyHistoryName, std::move(parts));
    return changed;
}

std::vector<HistoryItem> LiquifySession::BuildParts(Canvas* live) {
    // Ordem fixa: o item sai igual para o mesmo gesto, seja qual for a ordem interna do conjunto.
    std::vector<uint64_t> keys(touched_.begin(), touched_.end());
    std::sort(keys.begin(), keys.end());

    std::vector<HistoryItem> parts;
    for (const Target& target : targets_) {
        Layer* layer = live ? live->FindLayerById(target.layer_id) : nullptr;
        HistoryItem item = BuildPart(target, layer, keys);
        if (layer) {
            layer->BumpRevision();
        }
        if (HasTiles(item)) {
            parts.push_back(std::move(item));
        }
    }
    return parts;
}

} // namespace Draw
