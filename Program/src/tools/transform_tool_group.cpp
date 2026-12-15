// TransformTool — F39c: a mesma transformação em várias camadas (seleção do painel ou conteúdo de
// um grupo). As camadas continuam separadas: cada uma é capturada, transformada com a MESMA matriz
// e gravada de volta nela mesma. Separado de transform_tool.cpp (teto G5).
#include "transform_tool.hpp"
#include "transform_capture.hpp"

namespace Draw {

namespace {

[[nodiscard]] const Selection* ActiveSelection(const Canvas& canvas) noexcept {
    return canvas.GetSelection().HasSelection() ? &canvas.GetSelection() : nullptr;
}

} // namespace

void TransformTool::BeginGroup(Canvas& canvas, const std::vector<int>& layer_ids) {
    if (is_active_) {
        return;
    }
    std::vector<Layer*> layers;
    std::vector<int> ids;
    for (int id : layer_ids) {
        Layer* layer = canvas.FindLayerById(id);
        if (layer && layer->Type() == LayerType::Raster && !layer->IsLocked()) {
            layers.push_back(layer);
            ids.push_back(id);
        }
    }
    const RectI source = ResolveGroupSourceRect(canvas, layers);
    if (layers.empty() || source.IsEmpty()) {
        return;
    }

    is_pasted_layer_ = false;
    pasted_layer_id_ = 0;
    target_layer_id_ = 0;
    captured_mask_ = QImage();
    planes_ = TransformPlanes();
    orig_tiles_.clear();
    src_rect_ = source;

    // A prévia do gizmo é a composição dos alvos, tirada antes de limpar as camadas. A imagem de
    // cada camada não fica guardada: é refeita no Confirm a partir dos ladrilhos de antes, uma por
    // vez, para o gesto não segurar uma imagem inteira por camada na memória.
    const Selection* selection = ActiveSelection(canvas);
    captured_image_ = ComposeLayersPreview(canvas, ids, src_rect_, selection);

    group_targets_.clear();
    for (Layer* layer : layers) {
        GroupTarget target;
        target.layer_id = layer->Id();
        SnapshotTileRegion(layer, src_rect_, target.orig_tiles, /*only_missing=*/false);
        (void)CaptureAndClearLayerRegion(*layer, src_rect_, selection);
        (void)CaptureLayerPlanes(*layer, src_rect_, selection, target.planes);
        layer->BumpRevision();
        group_targets_.push_back(std::move(target));
    }
    ResetFrameToSource();
}

RectI TransformTool::ConfirmGroup(Canvas& canvas) {
    const Placement place = ComputePlacement();
    const int dx0 = place.bounds.left();
    const int dy0 = place.bounds.top();
    const RectI destination(dx0, dy0, place.bounds.right(), place.bounds.bottom());
    const Selection* selection = ActiveSelection(canvas);

    for (GroupTarget& target : group_targets_) {
        Layer* layer = canvas.FindLayerById(target.layer_id);
        if (!layer) {
            continue;
        }
        // Volta a camada ao estado do Begin e repete nela o caminho da transformação de uma camada
        // só: guardar o destino, capturar, transformar e gravar.
        RestoreTileSnapshot(*layer, target.orig_tiles);
        SnapshotTileRegion(layer, destination, target.orig_tiles, /*only_missing=*/true);
        const QImage captured = CaptureAndClearLayerRegion(*layer, src_rect_, selection);
        BlitImageToLayer(*layer, Reshape(captured, place), dx0, dy0);
        layer->Grid().PruneEmptyTiles();
        if (layer->HasMask()) {
            // A máscara refaz o mesmo caminho: volta ao estado do começo, é capturada e gravada
            // transformada. A umidade fica como o começo do gesto a deixou (trecho seco).
            RestoreGridSnapshot(layer->MaskGrid(), target.planes.orig_mask_tiles);
            const QImage mask = CaptureAndClearGridRegion(layer->MaskGrid(), src_rect_, selection);
            PlaceLayerMask(*layer, Reshape(mask, place), destination, target.planes);
        }
        layer->BumpRevision();
    }
    return FinishConfirm(canvas, place);
}

RectI TransformTool::CancelGroup(Canvas& canvas) {
    for (const GroupTarget& target : group_targets_) {
        if (Layer* layer = canvas.FindLayerById(target.layer_id)) {
            RestoreTileSnapshot(*layer, target.orig_tiles);
            layer->Grid().PruneEmptyTiles();
            RestoreLayerPlanes(*layer, target.planes);
            layer->BumpRevision();
        }
    }
    const RectI result = src_rect_;
    is_active_ = false;
    captured_image_ = QImage();
    group_targets_.clear();
    return result;
}

} // namespace Draw
