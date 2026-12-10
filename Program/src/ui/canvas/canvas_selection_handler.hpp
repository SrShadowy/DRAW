#pragma once

#include "../../core/types.hpp"

namespace Draw {

class CanvasWidget;
class SelectionLauncherWidget;

class CanvasSelectionHandler {
public:
    static void ConnectLauncher(CanvasWidget& widget, SelectionLauncherWidget& launcher);
    static void UpdateLauncher(CanvasWidget& widget);
    static void ExecuteCrop(CanvasWidget& widget);
    static void CropCanvas(CanvasWidget& widget, const RectI& target);
    static void InvertSelection(CanvasWidget& widget);
    static void ClearSelection(CanvasWidget& widget);
    static void FillSelection(CanvasWidget& widget);
    static void StartTransform(CanvasWidget& widget);
    static void ConfirmTransform(CanvasWidget& widget);
    static void CancelTransform(CanvasWidget& widget);
    static void MoveActiveLayer(CanvasWidget& widget, int32_t dx, int32_t dy);
    static void Copy(CanvasWidget& widget);
    static void Cut(CanvasWidget& widget);
    static void CutInRoom(CanvasWidget& widget);
    static void StartPastedTransform(CanvasWidget& widget, int layer_id);
    static void Paste(CanvasWidget& widget);
};

} // namespace Draw
