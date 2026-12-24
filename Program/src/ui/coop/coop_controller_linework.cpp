// CoopController: publicacao das edicoes de Linework (F14/C3b). Separado de
// coop_controller_edit.cpp (teto G5 — aquele arquivo passaria de 400 linhas).

#include "coop_controller.hpp"
#include "../main_window/startmain.h"

#include "../../core/linework/linework_model.hpp"
#include "../../net/coop_linework_messages.hpp"

namespace Draw {

void CoopController::OnLocalLineworkEdit(int layer_id, const LineworkChangeLog& log) {
    if (!session_ || !joined_ || !ShowingSessionCanvas()) {
        return;
    }
    std::vector<Coop::LineworkDelta> deltas;
    for (const LineworkStrokeChange& change : log.NetChanges()) {
        RectI dirty;
        if (change.before) {
            dirty = UnionRect(dirty, change.before->bounds);
        }
        if (change.after) {
            dirty = UnionRect(dirty, change.after->bounds);
        }
        if (!change.before && change.after) {
            deltas.push_back({Coop::LineworkOpKind::Add, change.after->id, *change.after, dirty});
        } else if (change.before && !change.after) {
            deltas.push_back({Coop::LineworkOpKind::Remove, change.id, {}, dirty});
        } else if (change.before && change.after) {
            deltas.push_back({Coop::LineworkOpKind::Replace, change.id, *change.after, dirty});
        }
    }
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
