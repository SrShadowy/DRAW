#include "canvas_key_handler.hpp"
#include "canvas_widget.hpp"
#include "canvas_linework_handler.hpp"
#include <algorithm>

namespace Draw {

namespace {

constexpr double kMinBrushSize = 0.5;
constexpr double kMaxBrushSize = 5000.0;
constexpr double kBrushShrinkFactor = 0.85;
constexpr double kBrushGrowFactor = 1.18;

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
            if (w.canvas_) {
                w.canvas_->GetSelection().Clear();
            }
            w.UpdateSelectionLauncher();
            w.update();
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
            if (w.canvas_) {
                w.canvas_->GetSelection().SelectAll(w.canvas_->Width(), w.canvas_->Height());
            }
            w.UpdateSelectionLauncher();
            w.update();
            return true;
        default:
            return false;
    }
}

bool CanvasKeyHandler::HandleBrushSizeShortcut(CanvasWidget& w, int key) {
    if (key != Qt::Key_BracketLeft && key != Qt::Key_BracketRight) {
        return false;
    }

    auto params = w.brush_engine_.Params();
    if (key == Qt::Key_BracketLeft) {
        params.size = std::max(kMinBrushSize, params.size * kBrushShrinkFactor);
    } else {
        params.size = std::min(kMaxBrushSize, params.size * kBrushGrowFactor);
    }
    w.brush_engine_.SetParams(params);
    emit w.brushParamsChanged(params);
    w.update();
    return true;
}

bool CanvasKeyHandler::HandleConfirmOrCancelKey(CanvasWidget& w, int key) {
    if (CanvasLineworkHandler::HandleKey(w, key)) {
        return true;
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
        w.canvas_->GetSelection().Clear();
        w.UpdateSelectionLauncher();
        w.update();
        return true;
    }
    return false;
}

bool CanvasKeyHandler::HandleKeyPress(CanvasWidget& w, QKeyEvent* event) {
    const int k = event->key();
    const auto mods = event->modifiers();

    if (k == Qt::Key_Control) {
        w.is_ctrl_held_ = true;
        w.UpdateCursorShape();
    } else if (k == Qt::Key_Shift) {
        w.is_shift_held_ = true;
        w.UpdateCursorShape();
    }

    if (k == Qt::Key_Space && !event->isAutoRepeat()) {
        w.is_space_held_ = true;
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

    if (HandleBrushSizeShortcut(w, k)) {
        return true;
    }

    if (HandleConfirmOrCancelKey(w, k)) {
        return true;
    }

    w.is_shift_held_ = (mods & Qt::ShiftModifier);
    w.update();
    return false;
}

bool CanvasKeyHandler::HandleKeyRelease(CanvasWidget& w, QKeyEvent* event) {
    if (event->key() == Qt::Key_Control) {
        w.is_ctrl_held_ = false;
        w.UpdateCursorShape();
    } else if (event->key() == Qt::Key_Shift) {
        w.is_shift_held_ = false;
        w.UpdateCursorShape();
    }

    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        w.is_space_held_ = false;
        if (!w.is_panning_ && w.active_nav_mode_ == CanvasWidget::NavMode::None) {
            w.UpdateCursorShape();
        }
        event->accept();
        return true;
    }

    w.is_shift_held_ = (event->modifiers() & Qt::ShiftModifier);
    w.is_ctrl_held_ = (event->modifiers() & Qt::ControlModifier);
    w.update();
    return false;
}

} // namespace Draw
