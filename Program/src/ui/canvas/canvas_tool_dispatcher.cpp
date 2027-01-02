#include "canvas_tool_dispatcher.hpp"
#include "canvas_widget.hpp"
#include "selection_cursor.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "../../core/base/types.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"

namespace Draw {

namespace {

constexpr float kToolZoomOutFactor = 0.8f;
constexpr float kToolZoomInFactor = 1.25f;

const char* SelectionHistoryDescription(ToolId tool_id) noexcept {
    switch (tool_id) {
        case ToolId::SelectRect: return DRAW_UI_TEXT("Draw::UiText", "Seleção: Retângulo");
        case ToolId::SelectLasso: return DRAW_UI_TEXT("Draw::UiText", "Seleção: Laço");
        case ToolId::SelectWand: return DRAW_UI_TEXT("Draw::UiText", "Seleção: Varinha");
        case ToolId::SelectPen: return DRAW_UI_TEXT("Draw::UiText", "Seleção: Caneta");
        case ToolId::SelectEraser: return DRAW_UI_TEXT("Draw::UiText", "Seleção: Borracha");
        default: return DRAW_UI_TEXT("Draw::UiText", "Seleção");
    }
}

// F41h: só o retângulo encaixa nas guias; laço, varinha e caneta de seleção seguem a mão.
Vec2 SnapSelection(const CanvasWidget& w, Vec2 c_pos) {
    return w.ActiveToolId() == ToolId::SelectRect ? CanvasSheetGuideHandler::Snap(w, c_pos) : c_pos;
}

} // namespace

bool CanvasToolDispatcher::ApplyBucketToolFill(CanvasWidget& w, Vec2 c_pos) {
    if (!w.canvas_) {
        return true;
    }

    auto tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Balde de Tinta"));
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    RectI dirty = BucketTool::Fill(
        *w.canvas_,
        static_cast<int32_t>(c_pos.x),
        static_cast<int32_t>(c_pos.y),
        w.brush_engine_.ActiveColor(),
        w.bucket_options_,
        &old_tiles);

    if (!dirty.IsEmpty()) {
        if (Layer* cur = w.canvas_->ActiveLayer()) {
            tx.CaptureWrittenTiles(*cur, old_tiles);
            tx.Commit();
            w.CoopSubmitTransaction(tx);
            emit w.historyChanged();
        }
        w.UpdateCompositeRect(dirty);
        w.update();
        emit w.strokeUpdated();
        emit w.strokeFinished();
    }
    return true;
}

bool CanvasToolDispatcher::ApplyGradientToolFill(CanvasWidget& w) {
    w.gradient_.is_dragging = false;
    if (!w.canvas_) {
        return true;
    }

    auto tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Gradiente"));
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    RectI dirty = GradientTool::Apply(
        *w.canvas_,
        w.gradient_.start,
        w.gradient_.end,
        ResolveGradient(w.gradient_.preset, w.brush_engine_.ActiveColor(), w.secondary_color_),
        w.gradient_.type,
        &old_tiles);

    if (!dirty.IsEmpty()) {
        if (Layer* cur = w.canvas_->ActiveLayer()) {
            tx.CaptureWrittenTiles(*cur, old_tiles);
            tx.Commit();
            w.CoopSubmitTransaction(tx);
            cur->BumpRevision();
            emit w.historyChanged();
        }
        w.UpdateCompositeRect(dirty);
        w.update();
        emit w.strokeUpdated();
        emit w.strokeFinished();
    }
    return true;
}

bool CanvasToolDispatcher::DispatchMoveAndSelectionPress(CanvasWidget& w, Vec2 c_pos, Qt::KeyboardModifiers mods) {
    if (w.active_tool_id_ == ToolId::Move) {
        if (!w.canvas_ || !w.CoopCanMoveActive()) {
            return true;
        }
        const std::vector<int> targets = CanvasSelectionHandler::GestureTargets(w);
        if (!targets.empty() && !CanvasSelectionHandler::CoopAllowsTargets(w, targets)) {
            return true;
        }
        w.coop_move_before_ = CanvasSelectionHandler::CoopGridsBefore(w, targets);
        if (w.move_tool_.MousePress(*w.canvas_, c_pos, targets)) {
            CanvasSheetGuideHandler::GrabLayers(w, targets, c_pos);
            w.setCursor(Qt::SizeAllCursor);
        }
        return true;
    }

    if (IsSelectionTool(w.active_tool_id_)) {
        if (w.canvas_) {
            const bool shift_held = w.ModifierHeld(ModifierFunction::SelectionAdd, mods);
            const bool ctrl_held = w.ModifierHeld(ModifierFunction::SelectionSubtract, mods);
            // Caneta e borracha de seleção usam o tamanho do painel (o mesmo do anel do cursor).
            w.selection_tool_.SetBrushDiameter(w.brush_engine_.Params().size);
            w.selection_tool_.Begin(w.active_tool_id_,
                                    SnapSelection(w, c_pos),
                                    *w.canvas_,
                                    w.wand_options_,
                                    CombineModeFromKeys(shift_held, ctrl_held));
            if (!w.selection_tool_.IsActive()) {
                // Varinha aplica no clique (ou não muda nada, e o registro é descartado).
                // Retângulo/laço continuam ativos e registram ao soltar.
                w.RecordSelectionHistory(w.selection_tool_.BeforeSelection(),
                                         SelectionHistoryDescription(w.active_tool_id_));
            }
            w.UpdateSelectionLauncher();
            w.update();
        }
        return true;
    }

    return false;
}

bool CanvasToolDispatcher::DispatchTransformPress(CanvasWidget& w, Vec2 c_pos) {
    if (!w.transform_tool_.IsActive()) {
        return false;
    }
    w.transform_tool_.SetViewZoom(w.ViewportZoom());
    if (w.transform_tool_.MousePress(c_pos)) {
        CanvasSheetGuideHandler::GrabTransform(w, c_pos);
        w.update();
        return true;
    }
    return true;
}

bool CanvasToolDispatcher::DispatchTransformMove(
    CanvasWidget& w,
    Vec2 c_pos,
    bool keep_aspect,
    bool ctrl_held) {
    if (!w.transform_tool_.IsActive()) {
        return false;
    }
    w.transform_tool_.SetViewZoom(w.ViewportZoom());
    w.setCursor(w.transform_tool_.GetCursor(c_pos));
    // Proporção presa ou canto livre (Ctrl) mandam mais que a guia; só mover encaixa com elas.
    const bool snaps = w.transform_tool_.DragHandle() == TransformHandle::Move || (!keep_aspect && !ctrl_held);
    const Vec2 to = snaps ? CanvasSheetGuideHandler::SnapGrab(w, c_pos) : c_pos;
    if (w.transform_tool_.MouseMove(to, keep_aspect, ctrl_held)) {
        w.update();
        return true;
    }
    return false;
}

bool CanvasToolDispatcher::DispatchTransformRelease(CanvasWidget& w) {
    if (!w.transform_tool_.IsActive()) {
        return false;
    }
    w.transform_tool_.MouseRelease();
    w.UpdateSelectionLauncher();
    w.update();
    return true;
}

bool CanvasToolDispatcher::DispatchToolPress(
    CanvasWidget& w,
    Vec2 c_pos,
    QPoint screen_pt,
    Qt::KeyboardModifiers mods) {
    if (w.active_tool_id_ == ToolId::Eyedropper) {
        CanvasEyedropperHandler::Begin(w, c_pos);   // mesmo gesto da tecla temporária
        return true;
    }

    if (w.active_tool_id_ == ToolId::Bucket) {
        if (!w.CoopCanEditActive()) {
            return true;
        }
        // F23e: arrastar/laço viram gesto; o clique segue no caminho de sempre.
        if (CanvasBucketHandler::UsesGesture(w)) {
            return CanvasBucketHandler::Press(w, c_pos);
        }
        return ApplyBucketToolFill(w, c_pos);
    }

    if (w.active_tool_id_ == ToolId::Gradient) {
        if (!w.CoopCanEditActive()) {
            return true;
        }
        w.gradient_.is_dragging = true;
        w.gradient_.start = c_pos;
        w.gradient_.end = c_pos;
        w.update();
        return true;
    }

    if (w.active_tool_id_ == ToolId::Crop) {
        if (w.CoopBlocksEdit(UiText::tr("Recorte"))) {
            return true;
        }
        w.crop_tool_.BeginDrag(CanvasSheetGuideHandler::Snap(w, c_pos));
        w.update();
        return true;
    }

    if (w.active_tool_id_ == ToolId::Ruler) {
        return CanvasGuideHandler::HandlePress(w, c_pos);   // F41c/F41d: não pinta nem cria histórico
    }

    if (DispatchMoveAndSelectionPress(w, c_pos, mods)) {
        return true;
    }

    if (w.active_tool_id_ == ToolId::Zoom) {
        const bool is_alt = (mods & Qt::AltModifier);
        const float factor = is_alt ? kToolZoomOutFactor : kToolZoomInFactor;
        w.SetZoomAt(static_cast<float>(w.ViewportZoom() * factor), screen_pt);
        return true;
    }

    if (w.active_tool_id_ == ToolId::Rotate) {
        w.RotateCW();
        return true;
    }

    if (w.ModifierHeld(ModifierFunction::StraightLine, mods) &&
        CanvasStrokeHandler::StraightLineShiftAvailable(w)) {
        w.DrawStraightLine(w.last_stroke_point_, c_pos);
        w.last_stroke_point_ = c_pos;
        w.update();
        return true;
    }

    return false;
}

bool CanvasToolDispatcher::DispatchToolMove(CanvasWidget& w, Vec2 c_pos, bool is_dragging) {
    if (w.bucket_gesture_.active) {
        return CanvasBucketHandler::Move(w, c_pos);
    }

    if (w.active_tool_id_ == ToolId::Gradient && w.gradient_.is_dragging) {
        w.gradient_.end = c_pos;
        w.update();
        return true;
    }

    // O mouse não marca is_mouse_drawing_ para estas ferramentas: vale o estado delas.
    if (w.active_tool_id_ == ToolId::Crop && w.crop_tool_.IsDragging()) {
        w.crop_tool_.UpdateDrag(CanvasSheetGuideHandler::Snap(w, c_pos));
        w.update();
        return true;
    }

    if (w.active_tool_id_ == ToolId::Ruler) {
        return CanvasGuideHandler::HandleMove(w, c_pos);
    }

    if (w.active_tool_id_ == ToolId::Move && (is_dragging || w.move_tool_.IsActive())) {
        if (w.move_tool_.RequestMove(CanvasSheetGuideHandler::SnapGrab(w, c_pos))) {
            w.update();   // o deslocamento sai na repintura (ApplyPendingMove)
            emit w.strokeUpdated();
        }
        return true;
    }

    if (w.selection_tool_.IsActive()) {
        w.selection_tool_.Update(w.active_tool_id_, SnapSelection(w, c_pos));
        w.update();
        return true;
    }

    return false;
}

void CanvasToolDispatcher::ApplyPendingMove(CanvasWidget& w) {
    std::vector<std::pair<int32_t, int32_t>> dirty;
    if (w.canvas_ && w.move_tool_.ApplyRequestedMove(*w.canvas_, dirty)) {
        w.MarkTilesDirty(dirty);
    }
}

bool CanvasToolDispatcher::DispatchToolRelease(CanvasWidget& w, Vec2 c_pos) {
    if (w.bucket_gesture_.active) {
        return CanvasBucketHandler::Release(w, c_pos);
    }

    if (w.active_tool_id_ == ToolId::Move) {
        ApplyPendingMove(w);
        w.update();   // também quando o arraste volta ao ponto de partida e nada é gravado
        std::vector<std::pair<int32_t, int32_t>> dirty;
        if (w.move_tool_.MouseRelease(*w.canvas_, w.History(), dirty)) {
            const auto [dx, dy] = w.move_tool_.LastOffset();
            w.CoopSubmitMoves(w.coop_move_before_, {dx, dy});
            w.CoopSubmitLineworkOfLastStep();
            w.MarkTilesDirty(dirty);
            emit w.historyChanged();
            emit w.strokeUpdated();
            emit w.strokeFinished();
        }
        w.coop_move_before_ = {};
        w.UpdateCursorShape();
        return true;
    }

    if (w.active_tool_id_ == ToolId::Gradient && w.gradient_.is_dragging) {
        return ApplyGradientToolFill(w);
    }

    if (w.active_tool_id_ == ToolId::Crop) {
        w.crop_tool_.EndDrag();
        w.update();
        return true;
    }

    if (w.active_tool_id_ == ToolId::Ruler) {
        return CanvasGuideHandler::HandleRelease(w);
    }

    if (w.selection_tool_.IsActive()) {
        w.selection_tool_.End(w.active_tool_id_, SnapSelection(w, c_pos), *w.canvas_);
        w.RecordSelectionHistory(w.selection_tool_.BeforeSelection(),
                                 SelectionHistoryDescription(w.active_tool_id_));
        w.UpdateSelectionLauncher();
        w.update();
        return true;
    }

    return false;
}

} // namespace Draw
