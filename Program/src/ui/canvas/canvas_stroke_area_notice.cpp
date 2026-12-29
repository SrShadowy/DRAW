#include "canvas_stroke_area_notice.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_widget.hpp"
#include "../../brush/brush_params.hpp"
#include "../../tools/stroke_area.hpp"

namespace Draw {

namespace {

constexpr int kNoLinesNoticeMs = 5000;

} // namespace

void WarnIfStrokeAreaHasNoLines(CanvasWidget& widget, const BrushParams& params) {
    CanvasBusyOverlay* overlay = widget.BusyOverlay();
    const std::shared_ptr<Canvas> canvas = widget.GetCanvas();
    if (!overlay || !canvas || !StaysInArea(params) || HasStrokeAreaLines(*canvas)) {
        return;
    }
    if (overlay->IsBusy() && overlay->Source() != BusySource::Stroke) {
        return;   // não toma o lugar de um aviso da sala ou de um trabalho em andamento
    }
    overlay->ShowNotice(UiText::tr("Falta uma camada de Referência"),
                        BusyTone::Warning, kNoLinesNoticeMs, BusySource::General);
}

} // namespace Draw
