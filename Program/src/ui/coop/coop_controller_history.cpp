// CoopController — o painel de histórico numa sala: só os passos deste participante, que são os que
// ele pode desfazer e refazer.
#include "coop_controller.hpp"
#include "../canvas/canvas_auto_shape_redraw.hpp"
#include "../main_window/startmain.h"

namespace Draw {

namespace {

HistoryPanelWidget::Step ToPanelStep(const Coop::CoopUndoUnits::Step& step) {
    return {QString::fromStdString(step.name), step.layer_id};
}

} // namespace

std::optional<HistoryPanelWidget::Steps> CoopController::RoomSteps() const {
    if (!session_ || !joined_ || !ShowingSessionCanvas()) {
        return std::nullopt;
    }
    const Coop::SessionHistory history = session_->OwnHistory();
    HistoryPanelWidget::Steps steps;
    steps.in_room = true;
    for (const auto& step : history.done) {
        steps.done.push_back(ToPanelStep(step));
    }
    for (auto it = history.undone.rbegin(); it != history.undone.rend(); ++it) {   // o próximo primeiro
        steps.undone.push_back(ToPanelStep(*it));
    }
    return steps;
}

// O passo local já foi gravado (Commit antes do envio): o nome dele vale na sala. A forma automática é
// gravada só quando fica pronta, depois do primeiro envio dela.
void CoopController::NameNextEditFromHistory() {
    const CanvasWidget& canvas = *window_.GetCanvasWidget();
    const auto& steps = canvas.History().UndoItems();
    const bool drawing_shape = CanvasAutoShapeRedraw::Active(canvas);
    session_->NameNextEdit(drawing_shape    ? CanvasAutoShapeRedraw::kStepName
                           : steps.empty() ? std::string()
                                           : steps.back().description);
}

Coop::MoveSent CoopController::SubmitMove(const Coop::MoveBase& base, Coop::PlaneMove move) {
    if (!session_ || !joined_ || !ShowingSessionCanvas()) {
        return {};
    }
    NameNextEditFromHistory();
    return session_->SubmitMove(base, move);
}

} // namespace Draw
