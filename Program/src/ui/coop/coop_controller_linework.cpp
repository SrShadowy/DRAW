// CoopController: publicacao das edicoes de Linework (F14/C3b). Separado de
// coop_controller_edit.cpp (teto G5 — aquele arquivo passaria de 400 linhas).

#include "coop_controller.hpp"
#include "../main_window/startmain.h"

#include "../../core/linework/linework_model.hpp"
#include "../../net/coop_linework_messages.hpp"

#include <algorithm>

namespace Draw {

namespace {

// Os traços novos, de baixo para cima, com a posição de cada um. Sem traço antigo acima, vão "por cima de
// todos": o que outro participante desenhou nesse meio-tempo não passa para a frente.
void PlaceAdded(std::vector<Coop::LineworkDelta>& added, const LineworkModel& model) {
    const auto& strokes = model.Strokes();
    for (Coop::LineworkDelta& delta : added) {
        if (const auto at = model.IndexOfStroke(delta.stroke_id)) {
            delta.index = static_cast<uint32_t>(*at);
        }
    }
    std::sort(added.begin(), added.end(), [](const auto& a, const auto& b) { return a.index < b.index; });
    size_t top = strokes.size();
    for (auto it = added.rbegin(); it != added.rend() && top > 0 && it->index == top - 1; ++it, --top) {
        it->index = Coop::kLineworkTop;
    }
}

} // namespace

void CoopController::OnLocalLineworkEdit(int layer_id, const LineworkChangeLog& log) {
    if (!session_ || !joined_ || !ShowingSessionCanvas()) {
        return;
    }
    std::vector<Coop::LineworkDelta> deltas;
    std::vector<Coop::LineworkDelta> added;
    for (const LineworkStrokeChange& change : log.NetChanges()) {
        RectI dirty;
        if (change.before) {
            dirty = UnionRect(dirty, change.before->bounds);
        }
        if (change.after) {
            dirty = UnionRect(dirty, change.after->bounds);
        }
        if (!change.before && change.after) {
            added.push_back({Coop::LineworkOpKind::Add, change.after->id, *change.after, dirty});
        } else if (change.before && !change.after) {
            deltas.push_back({Coop::LineworkOpKind::Remove, change.id, {}, dirty});
        } else if (change.before && change.after) {
            deltas.push_back({Coop::LineworkOpKind::Replace, change.id, *change.after, dirty});
        }
    }
    const Layer* layer = session_canvas_->FindLayerById(layer_id);
    if (layer && layer->Linework()) {
        PlaceAdded(added, *layer->Linework());
    }
    deltas.insert(deltas.end(), added.begin(), added.end());
    if (!deltas.empty()) {
        session_->PublishLocalLineworkEdits(layer_id, deltas);
    }
}

void CoopController::OnLineworkChanged(int) {
    if (!ShowingSessionCanvas()) {
        return;
    }
    window_.GetCanvasWidget()->update();
    window_.GetLayerPanelWidget()->UpdateThumbnails();
}

} // namespace Draw
