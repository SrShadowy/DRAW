#include "stroke_route.hpp"
#include "dab_accelerator.hpp"
#include "../core/base/ui_text_mark.hpp"

namespace Draw {

StrokeRoute DecideStrokeRoute(const StrokeRouteRequest& request) {
    StrokeRoute route;
    if (request.accelerator != nullptr) {
        const StrokeAssessment assessment = request.accelerator->AssessStroke(
            request.params, request.canvas, request.layer, request.paints_mask, request.context);
        route.missing = assessment.missing;
        route.reason = assessment.reason;
        if (assessment.Accepted()) {
            route.painter = StrokePainter::Gpu;
            route.reason = DRAW_UI_TEXT("Draw::UiText", "placa de vídeo");
            return route;
        }
        // A placa não sabe fazer este traço (falta um recurso): o trabalhador pode levá-lo.
        if (assessment.missing != 0 && request.worker_allowed) {
            route.painter = StrokePainter::Worker;
            route.reason = DRAW_UI_TEXT("Draw::UiText", "pincelada em segundo plano");
        }
        if (route.reason.empty()) {
            route.reason = DRAW_UI_TEXT("Draw::UiText", "processador");
        }
        return route;
    }
    if (request.worker_allowed) {
        route.painter = StrokePainter::Worker;
        route.reason = DRAW_UI_TEXT("Draw::UiText", "pincelada em segundo plano");
    } else {
        route.reason = DRAW_UI_TEXT("Draw::UiText", "processador");
    }
    return route;
}

} // namespace Draw
