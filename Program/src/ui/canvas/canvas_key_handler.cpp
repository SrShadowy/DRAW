#include "canvas_key_handler.hpp"
#include "canvas_widget.hpp"
#include "canvas_linework_handler.hpp"
#include "../tool_panels/tool_palette.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kMinBrushSize = 0.5;
constexpr double kMaxBrushSize = 5000.0;
constexpr double kBrushShrinkFactor = 0.85;
constexpr double kBrushGrowFactor = 1.18;
// Passo das teclas de densidade e dureza (fração de [0, 1]). Densidade nunca chega a 0: o pincel
// sumiria sem aviso.
constexpr double kBrushDensityStep = 0.05;
constexpr double kMinBrushDensity = 0.01;
constexpr double kBrushHardnessStep = 0.1;

} // namespace

bool CanvasKeyHandler::HandleCtrlKeyShortcut(CanvasWidget& w, Qt::KeyboardModifiers mods, int key) {
    if ((mods & Qt::ShiftModifier) && key == Qt::Key_Z) {
        w.Redo();
        return true;
    }
    if ((mods & Qt::ShiftModifier) && key == Qt::Key_I) {
        w.InvertSelection();
        return true;
    }

    switch (key) {
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            w.ZoomIn();
            return true;
        case Qt::Key_Minus:
        case Qt::Key_Underscore:
            w.ZoomOut();
            return true;
        case Qt::Key_0:
            w.ZoomReset();
            return true;
        case Qt::Key_Z:
            w.Undo();
            return true;
        case Qt::Key_Y:
            w.Redo();
            return true;
        case Qt::Key_T:
            w.StartTransform();
            return true;
        case Qt::Key_D:
            w.Deselect();
            return true;
        case Qt::Key_G:
            emit w.groupShortcutRequested();
            return true;
        case Qt::Key_C:
            w.Copy();
            return true;
        case Qt::Key_V:
            w.Paste();
            return true;
        case Qt::Key_X:
            w.Cut();
            return true;
        case Qt::Key_A:
            w.SelectAll();
            return true;
        default:
            return false;
    }
}

void CanvasKeyHandler::ApplyBrushParams(CanvasWidget& w, const BrushParams& params) {
    w.brush_engine_.SetParams(params);
    emit w.brushParamsChanged(params);
    w.update();
}

void CanvasKeyHandler::StepBrushSize(CanvasWidget& w, bool grow) {
    auto params = w.brush_engine_.Params();
    if (grow) {
        params.size = std::min(kMaxBrushSize, params.size * kBrushGrowFactor);
    } else {
        params.size = std::max(kMinBrushSize, params.size * kBrushShrinkFactor);
    }
    ApplyBrushParams(w, params);
}

void CanvasKeyHandler::StepBrushDensity(CanvasWidget& w, bool raise) {
    const double step = raise ? kBrushDensityStep : -kBrushDensityStep;
    SetBrushDensity(w, w.brush_engine_.Params().density + step);
}

void CanvasKeyHandler::SetBrushDensity(CanvasWidget& w, double density) {
    auto params = w.brush_engine_.Params();
    params.density = std::clamp(density, kMinBrushDensity, 1.0);
    ApplyBrushParams(w, params);
}

void CanvasKeyHandler::StepBrushHardness(CanvasWidget& w, bool raise) {
    auto params = w.brush_engine_.Params();
    const double step = raise ? kBrushHardnessStep : -kBrushHardnessStep;
    params.hardness = std::clamp(params.hardness + step, 0.0, 1.0);
    ApplyBrushParams(w, params);
}

double CanvasKeyHandler::BrushSizeAfterSteps(double size, double steps) noexcept {
    if (steps == 0) {
        return size;
    }
    return std::clamp(size * std::pow(kBrushGrowFactor, steps), kMinBrushSize, kMaxBrushSize);
}

double CanvasKeyHandler::BrushDensityAfterDelta(double density, double delta) noexcept {
    if (delta == 0) {
        return density;
    }
    return std::clamp(density + delta, kMinBrushDensity, 1.0);
}

void CanvasKeyHandler::SetBrushSizeAndDensity(CanvasWidget& w, double size, double density) {
    auto params = w.brush_engine_.Params();
    if (params.size == size && params.density == density) {
        return;
    }
    params.size = size;
    params.density = density;
    ApplyBrushParams(w, params);
}

// Ajuste fino pelas setas, como no Photoshop e no Clip Studio: o quadro da transformação, a
// camada (ferramenta Mover) ou o contorno da seleção (ferramentas de seleção).
bool CanvasKeyHandler::Nudge(CanvasWidget& w, int dx, int dy) {
    if (!w.canvas_) {
        return false;
    }
    if (w.transform_tool_.IsActive()) {
        if (w.transform_tool_.Nudge(dx, dy)) {
            w.UpdateSelectionLauncher();
            w.update();
        }
        return true;
    }
    if (w.active_tool_id_ == ToolId::Move) {
        if (!w.move_tool_.IsActive()) {
            w.MoveActiveLayer(dx, dy);
        }
        return true;
    }
    if (IsSelectionTool(w.active_tool_id_)) {
        return NudgeSelection(w, dx, dy);
    }
    return false;
}

bool CanvasKeyHandler::NudgeSelection(CanvasWidget& w, int dx, int dy) {
    Selection& selection = w.canvas_->GetSelection();
    if (!selection.HasSelection()) {
        return false;
    }
    if (w.selection_tool_.IsActive()) {
        return true;   // laço ou retângulo em andamento: a seta não briga com o arraste
    }
    Selection before = selection.SharedSnapshot();
    selection.Translate(dx, dy);
    HistoryManager& history = w.History();
    const HistoryItem* last = history.OpenLast();
    if (last && last->type == HistoryType::SelectionChange && last->selection_after->SameState(before)) {
        before = history.TakeOpenLast()->selection_before->SharedSnapshot();   // toques seguidos: um passo
    }
    if (history.RecordSelection(std::move(before), selection.SharedSnapshot(), DRAW_UI_TEXT("Draw::UiText", "Mover Seleção"))) {
        history.KeepLastOpen();
    }
    emit w.historyChanged();   // também quando a volta ao começo desfez o passo
    w.UpdateSelectionLauncher();
    w.update();
    return true;
}

bool CanvasKeyHandler::HandleConfirmOrCancelKey(CanvasWidget& w, int key) {
    if (CanvasLineworkHandler::HandleKey(w, key)) {
        return true;
    }
    if (CanvasLiquifyHandler::HandleKey(w, key)) {
        return true;   // F22: Enter aplica e Esc cancela a sessão de liquify
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (w.transform_tool_.IsActive()) {
            w.ConfirmTransform();
            return true;
        }
        if (w.active_tool_id_ == ToolId::Crop) {
            w.ExecuteCrop();
            return true;
        }
        return false;
    }

    if (key != Qt::Key_Escape) {
        return false;
    }

    if (CanvasSheetGuideHandler::CancelDrag(w)) {
        return true;   // F41h: a guia volta para onde estava
    }
    if (CanvasAutoShapeHandler::Drop(w)) {
        return true;   // F26b: fica o traço à mão
    }
    if (CanvasShapeHandler::Cancel(w)) {
        return true;   // F54: larga a forma sem desenhar
    }
    if (w.transform_tool_.IsActive()) {
        w.CancelTransform();
        return true;
    }
    if (w.move_tool_.IsActive() && w.canvas_) {
        std::vector<std::pair<int32_t, int32_t>> dirty;
        w.move_tool_.Cancel(*w.canvas_, dirty);
        w.UpdateCompositeTiles(dirty);
        w.UpdateCursorShape();
        w.update();
        return true;
    }
    if (w.active_tool_id_ == ToolId::Crop) {
        w.crop_tool_.Clear();
        w.update();
        return true;
    }
    if (w.canvas_ && w.canvas_->GetSelection().HasSelection()) {
        w.Deselect();
        return true;
    }
    return false;
}

bool CanvasKeyHandler::HandleKeyPress(CanvasWidget& w, QKeyEvent* event) {
    const int k = event->key();
    const auto mods = event->modifiers();

    if (k == Qt::Key_Control) {
        w.held_keys_.ctrl = true;
        w.UpdateCursorShape();
    } else if (k == Qt::Key_Shift) {
        w.held_keys_.shift = true;
        w.UpdateCursorShape();
    } else if (k == Qt::Key_Alt) {
        w.held_keys_.alt = true;
        w.UpdateCursorShape();
    }

    if (k == Qt::Key_Space && !event->isAutoRepeat()) {
        w.held_keys_.space = true;
        w.UpdateCursorShape();
        event->accept();
        return true;
    }

    if ((mods & Qt::ControlModifier) && HandleCtrlKeyShortcut(w, mods, k)) {
        return true;
    }

    if (k == Qt::Key_Delete || k == Qt::Key_Backspace) {
        if (mods & Qt::AltModifier) {
            w.FillSelection();
        } else {
            w.ClearSelection();
        }
        return true;
    }

    if (k == Qt::Key_F9 || k == Qt::Key_F3) {
        w.perf_monitor_.ToggleOverlay();
        w.update();
        return true;
    }

    if (HandleConfirmOrCancelKey(w, k)) {
        return true;
    }

    w.held_keys_.shift = (mods & Qt::ShiftModifier);
    w.update();
    return false;
}

bool CanvasKeyHandler::HandleKeyRelease(CanvasWidget& w, QKeyEvent* event) {
    if (event->key() == Qt::Key_Control) {
        w.held_keys_.ctrl = false;
        w.UpdateCursorShape();
    } else if (event->key() == Qt::Key_Shift) {
        w.held_keys_.shift = false;
        w.UpdateCursorShape();
    } else if (event->key() == Qt::Key_Alt) {
        w.held_keys_.alt = false;
        w.UpdateCursorShape();
    }
    if (event->key() == Qt::Key_Control || event->key() == Qt::Key_Shift || event->key() == Qt::Key_Alt) {
        w.update();   // some a linha-guia da reta (qualquer tecla pode ser a dela, F48)
        w.last_guide_screen_rect_ = QRect();
    }

    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        w.held_keys_.space = false;
        if (!w.nav_.is_panning && w.nav_.mode == CanvasNavigationState::Mode::None) {
            w.UpdateCursorShape();
        }
        event->accept();
        return true;
    }

    w.held_keys_.shift = (event->modifiers() & Qt::ShiftModifier);
    w.held_keys_.ctrl = (event->modifiers() & Qt::ControlModifier);
    w.held_keys_.alt = (event->modifiers() & Qt::AltModifier);
    w.update();
    return false;
}

} // namespace Draw
