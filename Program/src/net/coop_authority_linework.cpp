// CoopAuthority: Linework (F14/C3b). O modelo vetorial e a verdade; os tiles rasterizados sao
// difundidos no COMMIT (a rasterizacao usa double/float e pode divergir 1 canal entre plataformas).

#include "coop_authority.hpp"

#include "../core/linework/linework_history.hpp"
#include "../core/linework/linework_rasterizer.hpp"
#include "../core/tiles/sparse_grid.hpp"

#include <cmath>
#include <set>

namespace Draw::Coop {

std::optional<RectI> CoopAuthority::ApplyLineworkOp(
    uint16_t peer, const LineworkOpRequestMsg& request, std::optional<RejectedReason>& rejection) {
    rejection.reset();
    Layer* layer = canvas_.FindLayerById(request.layer_id);
    if (!layer || !layer->IsLinework() || !layer->Linework()) {
        rejection = RejectedReason::NoSuchLayer;
        return std::nullopt;
    }
    if (!CanEdit(peer, request.layer_id)) {
        rejection = RejectedReason::NotAllowed;
        return std::nullopt;
    }
    LineworkModel& model = *layer->Linework();
    // O estado inteiro da camada volta para todos num quadro só: o que não coubesse derrubaria a sala.
    if (request.kind != LineworkOpKind::Remove && !LineworkStateFits(model, request)) {
        rejection = RejectedReason::Invalid;
        return std::nullopt;
    }
    RectI dirty;
    switch (request.kind) {
        case LineworkOpKind::Add: {
            LineworkStroke stroke = request.stroke;
            stroke.id = model.NextId();   // id SEMPRE do Host
            if (stroke.id == kInvalidStrokeId || !model.InsertStroke(stroke, model.Strokes().size())) {
                rejection = RejectedReason::Invalid;
                return std::nullopt;
            }
            dirty = model.FindStroke(stroke.id)->bounds;
            break;
        }
        case LineworkOpKind::Remove: {
            const auto area = model.RemoveStroke(request.stroke_id);
            if (!area) {
                rejection = RejectedReason::NoSuchLayer;
                return std::nullopt;
            }
            dirty = *area;
            break;
        }
        case LineworkOpKind::Replace: {
            LineworkStroke stroke = request.stroke;
            stroke.id = request.stroke_id;
            const auto area = model.ReplaceStroke(stroke.id, std::move(stroke));
            if (!area) {
                rejection = RejectedReason::NoSuchLayer;
                return std::nullopt;
            }
            dirty = *area;
            break;
        }
        default:
            rejection = RejectedReason::Invalid;
            return std::nullopt;
    }
    // Grid oficial do Host. Traço de participante só pinta a folha: os nós podem estar muito longe dela.
    const RectI page(0, 0, canvas_.Width(), canvas_.Height());
    RasterizeLineworkArea(*layer, dirty, page);
    return dirty.Intersected(page);
}

CommitResult CoopAuthority::CommitLineworkArea(uint16_t author, uint32_t client_ref,
                                                int32_t layer_id, const RectI& changed) {
    const RectI dirty = changed.Intersected(LineworkPaintLimits(canvas_.Width(), canvas_.Height()));
    std::set<std::pair<int32_t, int32_t>> tiles;
    if (const Layer* layer = canvas_.FindLayerById(layer_id)) {
        layer->Grid().ForEachTileConst([&tiles](int32_t tx, int32_t ty, const Tile&) {
            tiles.emplace(tx, ty);
        });
    }
    if (!dirty.IsEmpty()) {
        const int32_t tx0 = static_cast<int32_t>(std::floor(static_cast<double>(dirty.x0) / Tile::SIZE));
        const int32_t ty0 = static_cast<int32_t>(std::floor(static_cast<double>(dirty.y0) / Tile::SIZE));
        const int32_t tx1 = static_cast<int32_t>(std::floor(static_cast<double>(dirty.x1 - 1) / Tile::SIZE));
        const int32_t ty1 = static_cast<int32_t>(std::floor(static_cast<double>(dirty.y1 - 1) / Tile::SIZE));
        for (int32_t ty = ty0; ty <= ty1; ++ty) {
            for (int32_t tx = tx0; tx <= tx1; ++tx) {
                tiles.emplace(tx, ty);
            }
        }
    }
    return MakeCommit(author, client_ref, CommitKind::Stroke, layer_id,
                      std::vector<std::pair<int32_t, int32_t>>(tiles.begin(), tiles.end()));
}

} // namespace Draw::Coop
