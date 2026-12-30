// F44 — comandos que mudam o tamanho do canvas (recortar e redimensionar). Ficam num arquivo
// próprio porque canvas_selection_handler.cpp e canvas_widget_commands.cpp já estão no teto (G5).
// Ambos anexam a seleção ao passo de histórico: o undo devolve pixels/dimensões e seleção juntos.

#include "canvas_linework_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/history/history_operations.hpp"
#include <algorithm>
#include <tuple>

namespace Draw {

void CanvasSelectionHandler::CropCanvas(CanvasWidget& widget, const RectI& target) {
    if (!widget.canvas_) {
        return;
    }
    int32_t clamped_x0 = std::clamp(target.x0, 0, widget.canvas_->Width() - 1);
    int32_t clamped_y0 = std::clamp(target.y0, 0, widget.canvas_->Height() - 1);
    int32_t clamped_x1 = std::clamp(target.x1, clamped_x0 + 1, widget.canvas_->Width());
    int32_t clamped_y1 = std::clamp(target.y1, clamped_y0 + 1, widget.canvas_->Height());
    RectI clamped(clamped_x0, clamped_y0, clamped_x1, clamped_y1);

    const Selection selection_before = widget.canvas_->GetSelection().SharedSnapshot();
    auto crop_data = std::make_shared<CropCanvasData>();
    crop_data->old_width = widget.canvas_->Width();
    crop_data->old_height = widget.canvas_->Height();
    crop_data->old_dpi = widget.canvas_->DPI();
    for (size_t i = 0; i < widget.canvas_->LayerCount(); ++i) {
        Layer* l = widget.canvas_->GetLayer(i);
        if (l) {
            // Grid de Linework e re-derivado do modelo no Undo: snapshotar os tiles seria copia
            // profunda inutil contra o orcamento de 512 MB do historico (I3). As grades raster
            // dividem os ladrilhos com a camada (ShareTiles): cópia só na escrita.
            if (l->Linework()) {
                crop_data->old_linework.emplace_back(l->Id(), *l->Linework());
            } else {
                crop_data->old_layer_grids.emplace_back(l->Id(), l->Grid().ShareTiles());
            }
            if (l->WetGrid().ActiveTileCount() > 0) {
                crop_data->old_wet_grids.emplace_back(l->Id(), l->WetGrid().ShareTiles());
            }
        }
    }

    if (widget.canvas_->Crop(clamped) == Status::Success) {
        crop_data->new_width = widget.canvas_->Width();
        crop_data->new_height = widget.canvas_->Height();
        crop_data->new_dpi = widget.canvas_->DPI();
        crop_data->shift_x = -clamped.x0;
        crop_data->shift_y = -clamped.y0;
        CanvasSheetGuideHandler::FollowSheet(widget, *crop_data, /*undo=*/false);
        for (size_t i = 0; i < widget.canvas_->LayerCount(); ++i) {
            Layer* l = widget.canvas_->GetLayer(i);
            if (l) {
                if (l->Linework()) {
                    crop_data->new_linework.emplace_back(l->Id(), *l->Linework());
                } else {
                    crop_data->new_layer_grids.emplace_back(l->Id(), l->Grid().ShareTiles());
                }
                // Mesmas camadas da lista antiga (mesmo que o recorte tenha levado toda a umidade):
                // o refazer precisa saber que o plano ficou vazio.
                const bool had_wet = std::any_of(crop_data->old_wet_grids.begin(), crop_data->old_wet_grids.end(),
                                                 [&](const auto& entry) { return entry.first == l->Id(); });
                if (had_wet) {
                    crop_data->new_wet_grids.emplace_back(l->Id(), l->WetGrid().ShareTiles());
                }
            }
        }
        widget.History().RecordCrop(std::move(crop_data));
        widget.History().AttachSelectionToLast(
            selection_before, widget.canvas_->GetSelection().SharedSnapshot());
        widget.RecompositeAll();
        emit widget.canvasCropped();
        emit widget.strokeUpdated();
        emit widget.strokeFinished();
        emit widget.historyChanged();
        UpdateLauncher(widget);
        widget.update();
    }
}

void CanvasSelectionHandler::ResizeCanvas(CanvasWidget& widget,
                                          int32_t new_width,
                                          int32_t new_height,
                                          CanvasAnchor anchor,
                                          double dpi) {
    if (!widget.canvas_) {
        return;
    }

    const Selection selection_before = widget.canvas_->GetSelection().SharedSnapshot();
    auto resize_data = std::make_shared<CropCanvasData>();
    CaptureCanvasSizeSnapshot(*widget.canvas_, *resize_data, /*previous=*/true);

    if (widget.canvas_->ResizeCanvas(new_width, new_height, anchor) != Status::Success) {
        return;
    }
    widget.canvas_->SetDPI(dpi);
    CaptureCanvasSizeSnapshot(*widget.canvas_, *resize_data, /*previous=*/false);

    std::tie(resize_data->shift_x, resize_data->shift_y) = CanvasResizeShift(
        resize_data->old_width, resize_data->old_height, new_width, new_height, anchor);
    CanvasSheetGuideHandler::FollowSheet(widget, *resize_data, /*undo=*/false);
    widget.History().RecordCanvasResize(std::move(resize_data));
    widget.History().AttachSelectionToLast(
        selection_before, widget.canvas_->GetSelection().SharedSnapshot());
    widget.RecompositeAll();
    emit widget.canvasCropped();
    emit widget.strokeUpdated();
    emit widget.strokeFinished();
    emit widget.historyChanged();
    UpdateLauncher(widget);
    widget.update();
}

void CanvasSelectionHandler::ReorientCanvas(CanvasWidget& widget, CanvasOrientation op,
                                            const std::string& description) {
    if (!widget.canvas_) {
        return;
    }
    const Selection selection_before = widget.canvas_->GetSelection().SharedSnapshot();
    auto data = std::make_shared<CropCanvasData>();
    CaptureCanvasSizeSnapshot(*widget.canvas_, *data, /*previous=*/true);
    if (widget.canvas_->Reorient(op) != Status::Success) {
        return;
    }
    CaptureCanvasSizeSnapshot(*widget.canvas_, *data, /*previous=*/false);

    data->turn = op;
    CanvasSheetGuideHandler::FollowSheet(widget, *data, /*undo=*/false);
    widget.History().RecordCanvasResize(std::move(data), description);
    widget.History().AttachSelectionToLast(
        selection_before, widget.canvas_->GetSelection().SharedSnapshot());
    widget.RecompositeAll();
    emit widget.canvasCropped();
    emit widget.strokeUpdated();
    emit widget.strokeFinished();
    emit widget.historyChanged();
    UpdateLauncher(widget);
    widget.update();
}

void CanvasSelectionHandler::AbandonGestures(CanvasWidget& widget) {
    if (!widget.canvas_) {
        return;
    }
    CancelTransform(widget);
    if (widget.move_tool_.IsActive()) {
        std::vector<std::pair<int32_t, int32_t>> dirty;
        widget.move_tool_.Cancel(*widget.canvas_, dirty);
    }
    CanvasLineworkHandler::Cancel(widget);
}

void CanvasWidget::ResizeCanvas(int32_t new_width, int32_t new_height, CanvasAnchor anchor,
                                double dpi) {
    if (CoopInSession()) {
        CropCanvasData change;
        change.old_width = canvas_->Width();
        change.old_height = canvas_->Height();
        if (coop_hooks_.resize_canvas && coop_hooks_.resize_canvas(new_width, new_height, anchor, dpi)) {
            std::tie(change.shift_x, change.shift_y) =
                CanvasResizeShift(change.old_width, change.old_height, new_width, new_height, anchor);
            CanvasSheetGuideHandler::FollowSheet(*this, change, /*undo=*/false);
            emit canvasCropped();
        }
        return;
    }
    CanvasSelectionHandler::ResizeCanvas(*this, new_width, new_height, anchor, dpi);
}

} // namespace Draw
