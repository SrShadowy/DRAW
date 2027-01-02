#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "selection_launcher_widget.hpp"
#include "../layers/layer_clipboard.hpp"
#include "../../core/history/history_operations.hpp"
#include "../../tools/selection_tool.hpp"
#include "../../tools/move_tool.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

void CanvasSelectionHandler::ConnectLauncher(CanvasWidget& widget, SelectionLauncherWidget& launcher) {
    QObject::connect(&launcher, &SelectionLauncherWidget::transformRequested, &widget, &CanvasWidget::StartTransform);
    QObject::connect(&launcher, &SelectionLauncherWidget::fillRequested, &widget, &CanvasWidget::FillSelection);
    QObject::connect(&launcher, &SelectionLauncherWidget::clearRequested, &widget, &CanvasWidget::ClearSelection);
    QObject::connect(&launcher, &SelectionLauncherWidget::invertRequested, &widget, &CanvasWidget::InvertSelection);

    QObject::connect(&launcher, &SelectionLauncherWidget::cropRequested, &widget, [&widget]() {
        if (widget.canvas_ && widget.canvas_->GetSelection().HasSelection()) {
            widget.CropCanvas(widget.canvas_->GetSelection().Bounds());
            UpdateLauncher(widget);
        }
    });

    QObject::connect(&launcher, &SelectionLauncherWidget::deselectRequested, &widget, [&widget]() {
        widget.Deselect();
    });

    QObject::connect(&launcher, &SelectionLauncherWidget::confirmTransformRequested, &widget, [&widget]() {
        ConfirmTransform(widget);
    });

    QObject::connect(&launcher, &SelectionLauncherWidget::cancelTransformRequested, &widget, [&widget]() {
        CancelTransform(widget);
    });

    QObject::connect(&launcher, &SelectionLauncherWidget::toggleSkewRequested, &widget, [&widget]() {
        if (widget.transform_tool_.IsActive()) {
            TransformMode next_mode = (widget.transform_tool_.Mode() == TransformMode::Skew)
                ? TransformMode::ScaleRotate
                : TransformMode::Skew;
            widget.transform_tool_.SetMode(next_mode);
            UpdateLauncher(widget);
            widget.update();
        }
    });

    QObject::connect(&launcher, &SelectionLauncherWidget::rotateCwRequested, &widget, [&widget]() {
        if (widget.transform_tool_.IsActive()) {
            widget.transform_tool_.RotateDegrees(90.0);
            UpdateLauncher(widget);
            widget.update();
        }
    });
}

void CanvasSelectionHandler::UpdateLauncher(CanvasWidget& widget) {
    if (!widget.selection_launcher_) {
        return;
    }

    if (!widget.canvas_->GetSelection().HasSelection() && !widget.transform_tool_.IsActive()) {
        widget.selection_launcher_->hide();
        return;
    }

    widget.selection_launcher_->SetTransformActive(
        widget.transform_tool_.IsActive(),
        widget.transform_tool_.Mode() == TransformMode::Skew
    );

    Vec2 center(widget.width() * 0.5, widget.height() * 0.5);
    QRectF screen_rect;

    if (widget.transform_tool_.IsActive()) {
        QRectF b = widget.transform_tool_.GetBoundingBox();
        Vec2 s0 = widget.CanvasToScreen(Vec2(b.left(), b.top()), center);
        Vec2 s1 = widget.CanvasToScreen(Vec2(b.right(), b.bottom()), center);
        screen_rect = QRectF(
            std::min(s0.x, s1.x),
            std::min(s0.y, s1.y),
            std::abs(s1.x - s0.x),
            std::abs(s1.y - s0.y)
        );
    } else {
        const RectI& b = widget.canvas_->GetSelection().Bounds();
        Vec2 s0 = widget.CanvasToScreen(Vec2(b.x0, b.y0), center);
        Vec2 s1 = widget.CanvasToScreen(Vec2(b.x1, b.y1), center);

        screen_rect = QRectF(
            std::min(s0.x, s1.x),
            std::min(s0.y, s1.y),
            std::abs(s1.x - s0.x),
            std::abs(s1.y - s0.y)
        );
    }

    widget.selection_launcher_->UpdatePosition(screen_rect, widget.size());
}

void CanvasSelectionHandler::ExecuteCrop(CanvasWidget& widget) {
    if (widget.crop_tool_.HasSelection()) {
        RectI r = widget.crop_tool_.SelectionRect();
        widget.crop_tool_.Clear();
        widget.CropCanvas(r);
        UpdateLauncher(widget);
    }
}

void CanvasSelectionHandler::ReplaceSelection(CanvasWidget& widget, const Selection& selection,
                                              const std::string& description) {
    if (!widget.canvas_) {
        return;
    }
    const Selection before = widget.canvas_->GetSelection().SharedSnapshot();
    widget.canvas_->GetSelection().AssignShared(selection);
    widget.RecordSelectionHistory(before, description);
    UpdateLauncher(widget);
    widget.update();
}

void CanvasSelectionHandler::InvertSelection(CanvasWidget& widget) {
    if (!widget.canvas_) {
        return;
    }
    const Selection before = widget.canvas_->GetSelection().SharedSnapshot();
    widget.canvas_->GetSelection().Invert(widget.canvas_->Width(), widget.canvas_->Height());
    widget.RecordSelectionHistory(before, DRAW_UI_TEXT("Draw::UiText", "Inverter Seleção"));
    UpdateLauncher(widget);
    widget.update();
}

void CanvasSelectionHandler::ClearSelection(CanvasWidget& widget) {
    ClearSelectedArea(widget, DRAW_UI_TEXT("Draw::UiText", "Limpar Seleção"));
}

void CanvasSelectionHandler::ClearSelectedArea(CanvasWidget& widget, const std::string& description) {
    if (!widget.canvas_) {
        return;
    }
    auto tx = widget.BeginTransaction(description);
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    RectI d = SelectionTool::ClearSelectedPixels(*widget.canvas_, &old_tiles);
    if (!d.IsEmpty()) {
        Layer* cur = widget.canvas_->ActiveLayer();
        if (cur) {
            tx.CaptureWrittenTiles(*cur, old_tiles);
            tx.Commit();
            widget.CoopSubmitTransaction(tx);
            cur->BumpRevision();
            emit widget.historyChanged();
        }
        widget.UpdateCompositeRect(d);
        emit widget.strokeUpdated();
        emit widget.strokeFinished();
        widget.update();
    }
}

void CanvasSelectionHandler::FillSelection(CanvasWidget& widget) {
    if (!widget.canvas_) {
        return;
    }
    auto tx = widget.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Preencher Seleção"));
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    RectI d = SelectionTool::FillSelection(*widget.canvas_, widget.brush_engine_.ActiveColor(), &old_tiles);
    if (!d.IsEmpty()) {
        Layer* cur = widget.canvas_->ActiveLayer();
        if (cur) {
            tx.CaptureWrittenTiles(*cur, old_tiles);
            tx.Commit();
            widget.CoopSubmitTransaction(tx);
            cur->BumpRevision();
            emit widget.historyChanged();
        }
        widget.UpdateCompositeRect(d);
        emit widget.strokeUpdated();
        emit widget.strokeFinished();
        widget.update();
    }
}

void CanvasSelectionHandler::StartTransform(CanvasWidget& widget) {
    if (widget.transform_tool_.IsActive()) {
        return;
    }
    const std::vector<int> targets = GestureTargets(widget);
    if (!targets.empty() && !CoopAllowsTargets(widget, targets)) {
        return;
    }
    if (targets.empty()) {
        widget.transform_tool_.Begin(*widget.canvas_);
    } else {
        widget.transform_tool_.BeginGroup(*widget.canvas_, targets);
    }
    widget.RecompositeAll();
    UpdateLauncher(widget);
    widget.update();
}

void CanvasSelectionHandler::ConfirmTransform(CanvasWidget& widget) {
    if (widget.transform_tool_.IsActive()) {
        bool is_pasted = widget.transform_tool_.IsPastedLayer();
        int pasted_id = widget.transform_tool_.PastedLayerId();
        const bool is_group = widget.transform_tool_.IsGroup();
        const Selection selection_before = widget.canvas_->GetSelection().SharedSnapshot();
        const size_t history_steps = widget.History().UndoSteps();

        RectI d = widget.transform_tool_.Confirm(*widget.canvas_);

        if (is_pasted) {
            widget.transform_tool_.ResetPastedState();
            int idx = widget.canvas_->FindLayerIndexById(pasted_id);
            if (idx >= 0) {
                widget.History().RecordAddLayer(static_cast<size_t>(idx), widget.canvas_->GetLayerPtr(static_cast<size_t>(idx)));
                emit widget.historyChanged();
            }
        } else if (is_group) {
            // F39c: os ladrilhos de antes de todas as camadas entram numa transação só, que vira
            // um passo de desfazer para o gesto inteiro.
            auto tx = widget.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Transformação Livre"));
            for (const TransformTool::GroupTarget& target : widget.transform_tool_.GroupTargets()) {
                if (!target.orig_tiles.empty()) {
                    tx.CaptureOldTiles(target.layer_id, target.orig_tiles);
                }
                tx.AdoptOldMaskTiles(target.layer_id, target.planes.orig_mask_tiles);
                tx.AdoptOldWetTiles(target.layer_id, target.planes.orig_wet_tiles);
                tx.AdoptLineworkChanges(target.layer_id, target.linework_changes);
            }
            tx.Commit();
            widget.CoopSubmitTransaction(tx);   // F39d: todas as camadas, um gesto na sala
            const auto& targets = widget.transform_tool_.GroupTargets();
            if (std::any_of(targets.begin(), targets.end(), [](const TransformTool::GroupTarget& target) {
                    return !target.linework_changes.Empty();
                })) {
                widget.CoopSubmitLineworkOfLastStep();
            }
            widget.transform_tool_.ResetGroupState();
            emit widget.historyChanged();
        } else {
            // A camada do gesto, não a ativa de agora: trocar de camada no meio não muda o alvo.
            const int layer_id = widget.transform_tool_.TargetLayerId();
            Layer* cur = widget.canvas_ ? widget.canvas_->FindLayerById(layer_id) : nullptr;
            if (cur != nullptr && !widget.transform_tool_.OldTiles().empty()) {
                auto tx = widget.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Transformação Livre"));
                tx.CaptureOldTiles(layer_id, widget.transform_tool_.OldTiles());
                tx.AdoptOldMaskTiles(layer_id, widget.transform_tool_.OldPlanes().orig_mask_tiles);
                tx.AdoptOldWetTiles(layer_id, widget.transform_tool_.OldPlanes().orig_wet_tiles);
                tx.Commit();
                widget.CoopSubmitTransaction(tx);
                if (cur) {
                    cur->BumpRevision();
                }
                emit widget.historyChanged();
            }
        }

        if (widget.History().UndoSteps() > history_steps) {
            widget.History().AttachSelectionToLast(
                selection_before, widget.canvas_->GetSelection().SharedSnapshot());
        }

        widget.UpdateCompositeRect(d);
        UpdateLauncher(widget);
        emit widget.strokeUpdated();
        emit widget.strokeFinished();
        widget.update();
    }
}

void CanvasSelectionHandler::CancelTransform(CanvasWidget& widget) {
    if (widget.transform_tool_.IsActive()) {
        bool is_pasted = widget.transform_tool_.IsPastedLayer();
        RectI d = widget.transform_tool_.Cancel(*widget.canvas_);

        if (is_pasted) {
            widget.RecompositeAll();
            emit widget.historyChanged();
        } else {
            widget.UpdateCompositeRect(d);
        }

        UpdateLauncher(widget);
        emit widget.strokeUpdated();
        emit widget.strokeFinished();
        widget.update();
    }
}

void CanvasSelectionHandler::MoveActiveLayer(CanvasWidget& widget, int32_t dx, int32_t dy) {
    if (!widget.canvas_) {
        return;
    }
    std::vector<std::pair<int32_t, int32_t>> dirty;
    const std::vector<int> targets = GestureTargets(widget);
    if (!targets.empty() && !CoopAllowsTargets(widget, targets)) {
        return;
    }
    const auto before = CoopGridsBefore(widget, targets);
    if (MoveTool::Nudge(*widget.canvas_, widget.History(), dx, dy, dirty, targets)) {
        widget.CoopSubmitMoves(before, {dx, dy});
        widget.CoopSubmitLineworkOfLastStep();
        widget.MarkTilesDirty(dirty);
        widget.update();
        emit widget.historyChanged();
        emit widget.strokeUpdated();
        emit widget.strokeFinished();
    }
}

void CanvasSelectionHandler::Copy(CanvasWidget& widget) {
    if (widget.canvas_) {
        LayerClipboard::Copy(*widget.canvas_);
    }
}

void CanvasSelectionHandler::Cut(CanvasWidget& widget) {
    if (!widget.canvas_) {
        return;
    }
    if (widget.canvas_->GetSelection().HasSelection()) {
        // Copiar + limpar: vale o que vale para o Delete (trava, máscara, linework) e, na sala, o
        // limpar já envia o delta.
        if (widget.CoopCanEditActive() && LayerClipboard::Copy(*widget.canvas_)) {
            ClearSelectedArea(widget, DRAW_UI_TEXT("Draw::UiText", "Recortar Seleção"));
        }
        return;
    }
    if (widget.CoopInSession()) {
        CutLayerInRoom(widget);
        return;
    }
    if (LayerClipboard::CutLayer(*widget.canvas_, &widget.History())) {
        widget.RecompositeAll();
        widget.update();
        emit widget.historyChanged();
        emit widget.strokeUpdated();
    }
}

void CanvasSelectionHandler::CutLayerInRoom(CanvasWidget& widget) {
    Canvas& canvas = *widget.canvas_;
    // A camada sai: o pedido vai pela mesma diferenca de arvore do painel.
    const Layer* active = canvas.ActiveLayer();
    if (!active || !widget.coop_hooks_.allow_stroke || !widget.coop_hooks_.allow_stroke(active->Id()) ||
        !LayerClipboard::CutLayer(canvas, nullptr)) {
        return;
    }
    widget.RecompositeAll();
    if (widget.coop_hooks_.layers_changed) {
        widget.coop_hooks_.layers_changed();
    }
    emit widget.strokeUpdated();
}

void CanvasSelectionHandler::StartPastedTransform(CanvasWidget& widget, int layer_id) {
    if (!widget.canvas_) {
        return;
    }
    if (widget.transform_tool_.IsActive()) {
        ConfirmTransform(widget);
    }
    widget.transform_tool_.BeginPastedLayer(*widget.canvas_, layer_id);
    UpdateLauncher(widget);
    widget.RecompositeAll();
    widget.update();
    emit widget.historyChanged();
    emit widget.strokeUpdated();
}

void CanvasSelectionHandler::Paste(CanvasWidget& widget) {
    if (!widget.canvas_) {
        return;
    }
    if (widget.CoopInSession()) {
        // Cola num canvas de rascunho e entrega o conteudo a sala, sem tocar no documento.
        Canvas scratch(widget.canvas_->Width(), widget.canvas_->Height(), widget.canvas_->DPI());
        scratch.GetSelection() = widget.canvas_->GetSelection();
        const size_t before = scratch.LayerCount();
        if (widget.coop_hooks_.paste_layer && LayerClipboard::Paste(scratch, nullptr) &&
            scratch.LayerCount() > before) {
            widget.coop_hooks_.paste_layer(scratch.GetLayer(scratch.LayerCount() - 1)->Clone());
        }
        return;
    }
    if (LayerClipboard::Paste(*widget.canvas_, nullptr)) {
        Layer* pasted = widget.canvas_->ActiveLayer();
        if (pasted) {
            StartPastedTransform(widget, pasted->Id());
        }
    }
}

} // namespace Draw
