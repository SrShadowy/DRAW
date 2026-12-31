#include "canvas_memory_guard.hpp"
#include "canvas_widget.hpp"
#include "canvas_linework_handler.hpp"
#include "canvas_overlay_renderer.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_navigation_handler.hpp"
#include "canvas_render_handler.hpp"
#include "../../core/base/types.hpp"
#include "../common/ui_text.hpp"

namespace Draw {

void CanvasWidget::UpdateCursorShape() {
    CanvasNavigationHandler::UpdateCursorShape(*this);
    CanvasEyedropperHandler::RefreshLoupe(*this);
}

void CanvasWidget::ExecuteCrop() {
    if (CoopBlocksEdit(UiText::tr("Recortar o canvas"))) {
        return;
    }
    CanvasSelectionHandler::ExecuteCrop(*this);
}

void CanvasWidget::InvertSelection() {
    CanvasSelectionHandler::InvertSelection(*this);
}

void CanvasWidget::ClearSelection() {
    if (!CoopCanEditActive()) {
        return;
    }
    CanvasSelectionHandler::ClearSelection(*this);
}

void CanvasWidget::FillSelection() {
    if (!CoopCanEditActive()) {
        return;
    }
    CanvasSelectionHandler::FillSelection(*this);
}

void CanvasWidget::StartTransform() {
    if (!CoopCanMoveActive()) {
        return;
    }
    CanvasSelectionHandler::StartTransform(*this);
}

void CanvasWidget::StartPastedTransform(int layer_id) {
    if (CoopBlocksEdit(UiText::tr("Colar"))) {
        return;
    }
    CanvasSelectionHandler::StartPastedTransform(*this, layer_id);
}

void CanvasWidget::ConfirmTransform() {
    CanvasSelectionHandler::ConfirmTransform(*this);
}

void CanvasWidget::CancelTransform() {
    CanvasSelectionHandler::CancelTransform(*this);
}

void CanvasWidget::MoveActiveLayer(int32_t dx, int32_t dy) {
    if (!CoopCanMoveActive()) {
        return;
    }
    CanvasSelectionHandler::MoveActiveLayer(*this, dx, dy);
}

void CanvasWidget::Copy() {
    CanvasSelectionHandler::Copy(*this);
}

void CanvasWidget::Cut() {
    CanvasSelectionHandler::Cut(*this);
}

void CanvasWidget::Paste() {
    CanvasSelectionHandler::Paste(*this);
}

void CanvasWidget::ApplyHistorySteps(int steps) {
    if (!canvas_) {
        return;
    }
    const int old_w = canvas_->Width();
    const int old_h = canvas_->Height();
    int applied = 0;
    while (applied < std::abs(steps) && (steps < 0 ? History().Undo(*canvas_) : History().Redo(*canvas_))) {
        CanvasSheetGuideHandler::FollowHistoryStep(*this, steps < 0);
        ++applied;
    }
    if (applied == 0) {
        return;
    }

    if (canvas_->Width() != old_w || canvas_->Height() != old_h) {
        emit canvasCropped();
    }
    RecompositeAll();
    CanvasSelectionHandler::UpdateLauncher(*this);
    emit historyChanged();
    emit strokeUpdated();
    emit strokeFinished();
}

void CanvasWidget::Undo() {
    if (!canvas_) {
        return;
    }
    CanvasStrokeHandler::SettlePendingStroke(*this);
    if (transform_tool_.IsActive()) {
        CanvasSelectionHandler::CancelTransform(*this);
        return;
    }
    // F22: com a sessão de liquify aberta, o desfazer volta um gesto dela.
    if (CanvasLiquifyHandler::UndoGesture(*this)) return;
    // Antes do coop e do histórico: os nós pendentes são só desta tela, não do documento.
    if (CanvasLineworkHandler::UndoPendingNode(*this)) return;
    if (CoopInSession()) {
        if (coop_hooks_.request_undo) {
            coop_hooks_.request_undo();
        }
        return;
    }
    ApplyHistorySteps(-1);
}

void CanvasWidget::Redo() {
    if (!canvas_) {
        return;
    }
    CanvasStrokeHandler::SettlePendingStroke(*this);
    if (CoopInSession()) {
        if (coop_hooks_.request_redo) {
            coop_hooks_.request_redo();
        }
        return;
    }
    ApplyHistorySteps(1);
}

void CanvasWidget::GoToHistoryStep(int done_steps, int shown_steps) {
    CanvasStrokeHandler::SettlePendingStroke(*this);
    if (!canvas_ || brush_engine_.IsInStroke()) {
        return;
    }
    if (transform_tool_.IsActive()) {
        CanvasSelectionHandler::CancelTransform(*this);
    }
    CanvasLineworkHandler::Cancel(*this);
    CanvasLiquifyHandler::Apply(*this);   // a sessão aberta vira o passo dela antes de contar
    if (!CoopInSession()) {
        ApplyHistorySteps(done_steps - static_cast<int>(History().UndoSteps()));
        return;
    }
    const std::function<void()>& request = done_steps < shown_steps ? coop_hooks_.request_undo : coop_hooks_.request_redo;
    for (int i = std::abs(done_steps - shown_steps); request && i > 0; --i) {
        request();
    }
}

void CanvasWidget::UpdateSelectionLauncher() {
    CanvasSelectionHandler::UpdateLauncher(*this);
}

void CanvasWidget::MarkTilesDirty(const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles) {
    pending_dirty_tiles_.MarkWhole(dirty_tiles);
}

void CanvasWidget::FlushPendingDirtyTiles() {
    CanvasRenderHandler::FlushPendingDirtyTiles(*this);
}

void CanvasWidget::UpdateOffscreenVisibleTiles() {
    CanvasRenderHandler::UpdateOffscreenVisibleTiles(*this);
}

void CanvasWidget::UpdateCompositeTiles(const std::vector<std::pair<int32_t, int32_t>>& dirty_tiles) {
    CanvasRenderHandler::UpdateCompositeTiles(*this, dirty_tiles);
}

void CanvasWidget::UpdateCompositeRect(const RectI& dirty_rect) {
    CanvasRenderHandler::UpdateCompositeRect(*this, dirty_rect);
}

void CanvasWidget::RecompositeAll() {
    CanvasRenderHandler::RecompositeAll(*this);
}

void CanvasWidget::RecompositeAppearance() {
    CanvasRenderHandler::RecompositeAppearance(*this);
}

QImage CanvasWidget::GetThumbnailImage(int max_w, int max_h) const {
    if (!canvas_) {
        return QImage();
    }
    return CanvasOverlayRenderer::CreateThumbnailImage(
        tile_cache_, canvas_->Width(), canvas_->Height(), max_w, max_h);
}

void CanvasWidget::DrawStraightLine(Vec2 p0, Vec2 p1) {
    CanvasStrokeHandler::DrawStraightLine(*this, p0, p1);
}

DocumentTransaction CanvasWidget::BeginTransaction(const std::string& desc) {
    return DocumentTransaction(*canvas_, History(), desc);
}

void CanvasWidget::BeginStrokeTransaction() {
    CanvasStrokeHandler::BeginStrokeTransaction(*this);
}

void CanvasWidget::CommitStrokeTransaction() {
    CanvasStrokeHandler::CommitStrokeTransaction(*this);
}

void CanvasWidget::CropCanvas(const RectI& target) {
    CanvasSelectionHandler::CropCanvas(*this, target);
}

QRect CanvasWidget::MapCanvasRectToScreen(const RectI& canvas_rect) const {
    return CanvasStrokeHandler::MapCanvasRectToScreen(*this, canvas_rect);
}

QRect CanvasWidget::CalculateCursorScreenRect(QPoint screen_pt) const {
    return CanvasStrokeHandler::CalculateCursorScreenRect(*this, screen_pt);
}

void CanvasWidget::UpdateCursorAt(QPoint screen_pt) {
    CanvasStrokeHandler::UpdateCursorAt(*this, screen_pt);
}

double CanvasWidget::PenPressure(double raw) const noexcept {
    if (pen_pressure_on_) {
        return ApplyPressureCurve(input_settings_.pressure_curve, raw);
    }
    return raw > 0 ? 1 : 0;
}

void CanvasWidget::ProcessStrokeInput(
    Vec2 screen_pos,
    double pressure,
    double tilt,
    double azimuth,
    double timestamp) {
    CanvasStrokeHandler::ProcessStrokeInput(*this, screen_pos, pressure, tilt, azimuth, timestamp);
    CanvasMemoryGuard::AfterStrokeStep(*this);
}

} // namespace Draw
