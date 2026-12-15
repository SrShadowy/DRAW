#include "canvas.hpp"
#include "canvas_grid_ops.hpp"
#include "../linework/linework_rasterizer.hpp"
#include <algorithm>

namespace Draw {

namespace {

// F44: a seleção acompanha o conteúdo e é recortada aos novos limites. O histórico devolve a
// seleção junto com pixels/dimensões: a UI anexa os estados antes/depois ao item de resize.
void ResizeSelection(Selection& selection,
                     int32_t off_x,
                     int32_t off_y,
                     int32_t new_width,
                     int32_t new_height) {
    if (!selection.HasSelection()) {
        return;
    }

    RectI bounds = selection.Bounds();
    bounds.x0 -= off_x;
    bounds.x1 -= off_x;
    bounds.y0 -= off_y;
    bounds.y1 -= off_y;
    bounds.x0 = std::clamp(bounds.x0, 0, new_width);
    bounds.x1 = std::clamp(bounds.x1, 0, new_width);
    bounds.y0 = std::clamp(bounds.y0, 0, new_height);
    bounds.y1 = std::clamp(bounds.y1, 0, new_height);
    if (bounds.IsEmpty()) {
        selection.Clear();
        return;
    }

    if (selection.Kind() == SelectionKind::Rect) {
        selection.SelectRect(bounds);
        return;
    }

    SparseGrid mask = CropGridToCanvas(selection.MaskGrid(), off_x, off_y, new_width, new_height);
    if (mask.ActiveTileCount() == 0) {
        selection.Clear();
        return;
    }
    selection.SelectMask(std::move(mask), bounds);
}

} // namespace

Status Canvas::ResizeCanvas(int32_t new_width, int32_t new_height, CanvasAnchor anchor) noexcept {
    if (new_width < kMinCanvasDimensionPx || new_width > kMaxCanvasDimensionPx ||
        new_height < kMinCanvasDimensionPx || new_height > kMaxCanvasDimensionPx) {
        return Status::InvalidParam;
    }

    const int32_t old_width = width_;
    const int32_t old_height = height_;
    if (new_width == old_width && new_height == old_height) {
        return Status::Success;
    }

    // TopLeft preserva as coordenadas. Center desloca o conteúdo metade da diferença; o offset é o
    // inverso do deslocamento (mesma convenção de CropGridToCanvas).
    int32_t shift_x = 0;
    int32_t shift_y = 0;
    if (anchor == CanvasAnchor::Center) {
        shift_x = (new_width - old_width) / 2;
        shift_y = (new_height - old_height) / 2;
    }
    const int32_t off_x = -shift_x;
    const int32_t off_y = -shift_y;

    // Crescer sem deslocar não copia pixel nenhum: basta mudar as dimensões. Qualquer outro caso
    // reamostra as grades para aplicar o deslocamento e/ou descartar o que ficou fora.
    const bool grow_only = new_width >= old_width && new_height >= old_height;
    const bool remap = off_x != 0 || off_y != 0 || !grow_only;

    for (auto& layer : layers_) {
        if (!layer) {
            continue;
        }

        if (LineworkModel* model = layer->Linework()) {
            // O grid de Linework é DERIVADO do modelo: nunca copiar tiles; deslocar os nós (quando
            // houver) e rasterizar de novo dentro do canvas novo. Crescer revela a parte do traço
            // que estava fora do canvas antigo.
            if (remap && (off_x != 0 || off_y != 0)) {
                model->Translate(shift_x, shift_y);
            }
            RasterizeLineworkInCanvas(*model, layer->Grid(), new_width, new_height);
            layer->BumpRevision();
        } else if (remap) {
            layer->Grid() = CropGridToCanvas(layer->Grid(), off_x, off_y, new_width, new_height);
            layer->Grid().PruneEmptyTiles();
            if (layer->HasMask()) {
                layer->MaskGrid() = CropGridToCanvas(layer->MaskGrid(), off_x, off_y,
                                                     new_width, new_height);
                layer->MaskGrid().PruneEmptyTiles();
            }
            if (layer->WetGrid().ActiveTileCount() > 0) {
                layer->WetGrid() = CropGridToCanvas(layer->WetGrid(), off_x, off_y,
                                                    new_width, new_height);
                layer->WetGrid().PruneEmptyTiles();
            }
            layer->BumpRevision();
        }
    }

    width_ = new_width;
    height_ = new_height;
    // Crescer sem deslocar não mexe na seleção (ela já cabe no canvas antigo); evita copiar a
    // máscara de seleção à toa.
    if (remap) {
        ResizeSelection(selection_, off_x, off_y, new_width, new_height);
    }
    return Status::Success;
}

} // namespace Draw
