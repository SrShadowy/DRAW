#pragma once

#include "../../core/types.hpp"
#include "../../core/canvas.hpp"

namespace Draw {

class CanvasWidget;
class SelectionLauncherWidget;

class CanvasSelectionHandler {
public:
    static void ConnectLauncher(CanvasWidget& widget, SelectionLauncherWidget& launcher);
    static void UpdateLauncher(CanvasWidget& widget);
    static void ExecuteCrop(CanvasWidget& widget);
    static void CropCanvas(CanvasWidget& widget, const RectI& target);
    // F44: muda o tamanho do canvas atual (um passo de desfazer), preservando o conteúdo.
    static void ResizeCanvas(CanvasWidget& widget,
                             int32_t new_width,
                             int32_t new_height,
                             CanvasAnchor anchor,
                             double dpi);
    static void InvertSelection(CanvasWidget& widget);
    // Cresce (delta > 0) ou encolhe (delta < 0) a borda em |delta| px, com canto reto ou redondo.
    static void MorphSelection(CanvasWidget& widget, int32_t delta_px, bool round_corner);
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
