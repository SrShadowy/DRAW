// TransformTool — F39c: a mesma transformação em várias camadas (seleção do painel ou conteúdo de
// um grupo). As camadas continuam separadas: cada uma é capturada, transformada com a MESMA matriz
// e gravada de volta nela mesma. Separado de transform_tool.cpp (teto G5).
#include "transform_tool.hpp"
#include "transform_capture.hpp"
#include "../core/layers/layer_tree.hpp"
#include "../core/linework/linework_mapping.hpp"
#include "../core/linework/linework_rasterizer.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

[[nodiscard]] const Selection* ActiveSelection(const Canvas& canvas) noexcept {
    return canvas.GetSelection().HasSelection() ? &canvas.GetSelection() : nullptr;
}

// Os traços que o gesto leva: todos ou, com seleção, os que têm algum nó dentro dela (inteiros: um
// traço não se parte no meio).
[[nodiscard]] std::vector<LineworkStrokeId> StrokesOfGesture(const LineworkModel& model, const Selection* selection) {
    if (!selection) {
        return AllStrokeIds(model);
    }
    std::vector<LineworkStrokeId> ids;
    for (const LineworkStroke& stroke : model.Strokes()) {
        const bool inside = std::any_of(stroke.nodes.begin(), stroke.nodes.end(), [selection](const ControlNode& n) {
            return selection->IsSelected(static_cast<int32_t>(std::floor(n.position.x)),
                                         static_cast<int32_t>(std::floor(n.position.y)));
        });
        if (inside) {
            ids.push_back(stroke.id);
        }
    }
    return ids;
}

// Pixels da camada só com os traços `ids` (keep) ou sem eles. O modelo não muda durante o gesto.
void ShowStrokes(Layer& layer, const RectI& paint_limits, const std::vector<LineworkStrokeId>& ids, bool keep) {
    const LineworkModel shown = FilterStrokes(*layer.Linework(), ids, keep);
    layer.Grid().Clear();
    RasterizeLinework(shown, layer.Grid(), shown.TotalBounds().Intersected(paint_limits));
    layer.BumpRevision();
}

} // namespace

void TransformTool::BeginGroup(Canvas& canvas, const std::vector<int>& layer_ids) {
    if (is_active_) {
        return;
    }
    paint_limits_ = LineworkPaintLimits(canvas.Width(), canvas.Height());
    std::vector<Layer*> layers;
    std::vector<int> ids;
    std::vector<int> vector_ids;
    std::vector<std::vector<LineworkStrokeId>> strokes;   // por camada; vazio nas que não são Linework
    RectI stroke_bounds;
    const Selection* selection = ActiveSelection(canvas);
    for (int id : layer_ids) {
        Layer* layer = canvas.FindLayerById(id);
        const bool masked_folder = layer && layer->Type() == LayerType::Folder && layer->HasMask();
        if (layer && (layer->Type() == LayerType::Raster || masked_folder) && !IsLayerLocked(canvas, *layer)) {
            layers.push_back(layer);
            ids.push_back(id);
            strokes.emplace_back();
        } else if (layer && layer->Linework() && !IsLayerLocked(canvas, *layer)) {
            std::vector<LineworkStrokeId> picked = StrokesOfGesture(*layer->Linework(), selection);
            if (picked.empty()) {
                continue;
            }
            stroke_bounds = UnionRect(stroke_bounds, BoundsOfStrokes(*layer->Linework(), picked));
            ShowStrokes(*layer, paint_limits_, picked, /*keep=*/true);   // para a prévia, logo abaixo
            layers.push_back(layer);
            (selection ? vector_ids : ids).push_back(id);
            strokes.push_back(std::move(picked));
        }
    }
    RectI source = ResolveGroupSourceRect(canvas, layers);
    stroke_bounds = stroke_bounds.Intersected(paint_limits_);   // o quadro não segue um nó perdido longe da folha
    if (selection) {   // o traço escolhido vai inteiro, mesmo saindo da seleção
        source = layers.size() == vector_ids.size() ? stroke_bounds : UnionRect(source, stroke_bounds);
    }
    if (layers.empty() || source.IsEmpty()) {
        return;
    }

    is_pasted_layer_ = false;
    pasted_layer_id_ = 0;
    target_layer_id_ = 0;
    captured_mask_ = QImage();
    masked_preview_ = QImage();
    planes_ = TransformPlanes();
    orig_tiles_.clear();
    src_rect_ = source;

    // A prévia do gizmo é a composição dos alvos, tirada antes de limpar as camadas. A imagem de
    // cada camada não fica guardada: é refeita no Confirm a partir dos ladrilhos de antes, uma por
    // vez, para o gesto não segurar uma imagem inteira por camada na memória.
    captured_image_ = ComposeLayersPreview(canvas, ids, src_rect_, selection);
    if (!vector_ids.empty()) {
        QPainter(&captured_image_).drawImage(0, 0, ComposeLayersPreview(canvas, vector_ids, src_rect_, nullptr));
    }

    group_targets_.clear();
    for (size_t i = 0; i < layers.size(); ++i) {
        Layer* layer = layers[i];
        GroupTarget target;
        target.layer_id = layer->Id();
        if (!strokes[i].empty()) {
            ShowStrokes(*layer, paint_limits_, strokes[i], /*keep=*/false);
            (void)CaptureLayerPlanes(*layer, src_rect_, selection, target.planes);
            target.strokes = std::move(strokes[i]);
            group_targets_.push_back(std::move(target));
            continue;
        }
        SnapshotTileRegion(layer, src_rect_, target.orig_tiles, /*only_missing=*/false);
        (void)CaptureAndClearLayerRegion(*layer, src_rect_, selection);
        (void)CaptureLayerPlanes(*layer, src_rect_, selection, target.planes);
        layer->BumpRevision();
        group_targets_.push_back(std::move(target));
    }
    ResetFrameToSource();
}

RectI TransformTool::TransformStrokes(Layer& layer, GroupTarget& target, const Placement& place) const {
    QTransform to_canvas = place.xf;
    if (!place.has_quad) {
        to_canvas = QTransform::fromTranslate(dst_rect_.x(), dst_rect_.y());
        to_canvas.scale(dst_rect_.width() / captured_image_.width(), dst_rect_.height() / captured_image_.height());
    }
    if (!to_canvas.isInvertible()) {
        ShowStrokes(layer, paint_limits_, {}, /*keep=*/false);   // quadro achatado numa linha: os traços voltam ao lugar
        return src_rect_;
    }
    const double determinant = to_canvas.determinant();
    const QPointF origin(src_rect_.x0, src_rect_.y0);
    RectI dirty;
    target.linework_changes = MapLineworkStrokes(layer, target.strokes, [&](ControlNode& node) {
        const QPointF local = QPointF(node.position.x, node.position.y) - origin;
        const QPointF moved = to_canvas.map(local);
        // Quanto a área cresce em volta do nó (na perspectiva muda de ponto a ponto).
        const double w = to_canvas.m13() * local.x() + to_canvas.m23() * local.y() + to_canvas.m33();
        const double scale = std::sqrt(std::abs(determinant / (w * w * w)));
        // As direções fixas seguem a derivada do mapa no nó.
        const auto map_direction = [&](Vec2 d) {
            const double dw = to_canvas.m13() * d.x + to_canvas.m23() * d.y;
            return Vec2((to_canvas.m11() * d.x + to_canvas.m21() * d.y - moved.x() * dw) / w,
                        (to_canvas.m12() * d.x + to_canvas.m22() * d.y - moved.y() * dw) / w);
        };
        for (std::optional<Vec2>* tangent : {&node.tangent_in, &node.tangent_out}) {
            if (*tangent) {
                *tangent = map_direction(**tangent);
            }
        }
        node.position = Vec2(moved.x(), moved.y());
        node.weight = static_cast<float>(std::min<double>(node.weight * scale, kLineworkMaxWeightPx));
    }, paint_limits_, &dirty);
    return dirty;
}

void TransformTool::PlaceTargetMask(Layer& layer, GroupTarget& target, const Placement& place,
                                    const Selection* selection) const {
    if (!layer.HasMask()) {
        return;
    }
    RestoreGridSnapshot(layer.MaskGrid(), target.planes.orig_mask_tiles);
    const QImage mask = CaptureAndClearGridRegion(layer.MaskGrid(), src_rect_, selection);
    const RectI destination(place.bounds.left(), place.bounds.top(), place.bounds.right(), place.bounds.bottom());
    PlaceLayerMask(layer, Reshape(mask, place), destination, target.planes);
}

RectI TransformTool::ConfirmGroup(Canvas& canvas) {
    const Placement place = ComputePlacement();
    const int dx0 = place.bounds.left();
    const int dy0 = place.bounds.top();
    const RectI destination(dx0, dy0, place.bounds.right(), place.bounds.bottom());
    const Selection* selection = ActiveSelection(canvas);

    RectI stroke_area;   // a curva pode passar um pouco do quadro

    for (GroupTarget& target : group_targets_) {
        Layer* layer = canvas.FindLayerById(target.layer_id);
        if (!layer) {
            continue;
        }
        if (!target.strokes.empty()) {
            if (layer->Linework()) {
                stroke_area = UnionRect(stroke_area, TransformStrokes(*layer, target, place));
                if (target.linework_changes.Empty()) {   // os traços voltaram ao lugar: a máscara também
                    RestoreLayerPlanes(*layer, target.planes);
                } else {
                    PlaceTargetMask(*layer, target, place, selection);
                }
            }
            continue;
        }
        // Volta a camada ao estado do Begin e repete nela o caminho da transformação de uma camada
        // só: guardar o destino, capturar, transformar e gravar.
        RestoreTileSnapshot(*layer, target.orig_tiles);
        SnapshotTileRegion(layer, destination, target.orig_tiles, /*only_missing=*/true);
        const QImage captured = CaptureAndClearLayerRegion(*layer, src_rect_, selection);
        BlitImageToLayer(*layer, Reshape(captured, place), dx0, dy0);
        layer->Grid().PruneEmptyTiles();
        // A umidade fica como o começo do gesto a deixou (trecho seco).
        PlaceTargetMask(*layer, target, place, selection);
        layer->BumpRevision();
    }
    return UnionRect(FinishConfirm(canvas, place), stroke_area);
}

RectI TransformTool::CancelGroup(Canvas& canvas) {
    for (const GroupTarget& target : group_targets_) {
        Layer* layer = canvas.FindLayerById(target.layer_id);
        if (layer && layer->Linework()) {
            ShowStrokes(*layer, paint_limits_, {}, /*keep=*/false);
            RestoreLayerPlanes(*layer, target.planes);
        } else if (layer) {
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
