// CoopController — o painel de histórico numa sala: só os passos deste participante, que são os que
// ele pode desfazer e refazer.
#include "coop_controller.hpp"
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

} // namespace Draw
