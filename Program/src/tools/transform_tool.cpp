#include "transform_tool.hpp"
#include "transform_capture.hpp"
#include "transform_geometry.hpp"
#include "transform_overlay.hpp"
#include "../core/base/types.hpp"
#include "../core/layers/layer_tree.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Draw {

namespace {

void ResetCornersFromRect(const QRectF& rect, QPointF corners[4]) noexcept {
    corners[0] = rect.topLeft();
    corners[1] = rect.topRight();
    corners[2] = rect.bottomRight();
    corners[3] = rect.bottomLeft();
}

void UpdateSelectionAfterConfirm(Canvas& canvas,
                                 bool is_distorted,
                                 const QPointF corners[4],
                                 int dx0,
                                 int dy0,
                                 int dx1,
                                 int dy1) {
    if (!canvas.GetSelection().HasSelection()) {
        return;
    }

    if (is_distorted) {
        const std::vector<Vec2> poly_pts = {
            Vec2(corners[0].x(), corners[0].y()),
            Vec2(corners[1].x(), corners[1].y()),
            Vec2(corners[2].x(), corners[2].y()),
            Vec2(corners[3].x(), corners[3].y())
        };
        canvas.GetSelection().SelectPolygon(poly_pts, canvas.Width(), canvas.Height());
    } else {
        canvas.GetSelection().SelectRect(RectI(dx0, dy0, dx1 + 1, dy1 + 1));
    }
}

} // namespace

void TransformTool::Begin(Canvas& canvas) {
    if (is_active_) {
        return;
    }
    Layer* layer = canvas.ActiveLayer();
    if (!layer || IsLayerLocked(canvas, *layer) || layer->Type() == LayerType::Folder) {
        return;
    }
    if (layer->IsLinework()) {
        BeginGroup(canvas, {layer->Id()});   // o caminho das várias camadas já sabe levar traços
        return;
    }

    is_pasted_layer_ = false;
    pasted_layer_id_ = 0;
    group_targets_.clear();

    src_rect_ = ResolveTransformSourceRect(canvas, *layer, /*respect_selection=*/true);
    orig_tiles_.clear();
    SnapshotTileRegion(layer, src_rect_, orig_tiles_, /*only_missing=*/false);

    const Selection* sel_ptr = canvas.GetSelection().HasSelection() ? &canvas.GetSelection() : nullptr;
    captured_image_ = CaptureAndClearLayerRegion(*layer, src_rect_, sel_ptr);
    target_layer_id_ = layer->Id();
    captured_mask_ = CaptureLayerPlanes(*layer, src_rect_, sel_ptr, planes_);
    masked_preview_ = layer->MaskHides() ? HiddenByMask(captured_image_, captured_mask_) : QImage();

    ResetFrameToSource();
}

// O quadro começa em cima da área capturada, sem distorção, com a ferramenta ligada.
void TransformTool::ResetFrameToSource() {
    dst_rect_ = QRectF(src_rect_.x0, src_rect_.y0, captured_image_.width(), captured_image_.height());
    ResetCornersFromRect(dst_rect_, corners_);
    is_distorted_ = false;
    is_active_ = true;
    current_handle_ = TransformHandle::None;
}

void TransformTool::BeginPastedLayer(Canvas& canvas, int layer_id) {
    if (is_active_) {
        Confirm(canvas);
    }
    Layer* layer = canvas.FindLayerById(layer_id);
    if (!layer || layer->IsLocked() || layer->Type() == LayerType::Folder || layer->IsLinework()) {
        return;
    }

    is_pasted_layer_ = true;
    pasted_layer_id_ = layer_id;
    group_targets_.clear();

    src_rect_ = ResolveTransformSourceRect(canvas, *layer, /*respect_selection=*/false);
    orig_tiles_.clear();
    captured_image_ = CaptureAndClearLayerRegion(*layer, src_rect_, /*selection=*/nullptr);
    target_layer_id_ = layer_id;
    captured_mask_ = QImage();
    masked_preview_ = QImage();
    planes_ = TransformPlanes();

    dst_rect_ = ComputePastedInitialRect(canvas.Width(),
                                         canvas.Height(),
                                         src_rect_,
                                         captured_image_.width(),
                                         captured_image_.height());
    ResetCornersFromRect(dst_rect_, corners_);
    is_distorted_ = false;
    is_active_ = true;
    current_handle_ = TransformHandle::None;
}

void TransformTool::RotateDegrees(double deg) {
    if (!is_active_) {
        return;
    }
    is_distorted_ = true;
    ApplyTransformRotation(corners_, deg);
}

void TransformTool::FlipH() {
    if (!is_active_) {
        return;
    }
    FlipTransformHorizontal(corners_);
}

void TransformTool::FlipV() {
    if (!is_active_) {
        return;
    }
    FlipTransformVertical(corners_);
}

TransformTool::Placement TransformTool::ComputePlacement() const {
    const QPolygonF src_quad({
        QPointF(0, 0),
        QPointF(captured_image_.width(), 0),
        QPointF(captured_image_.width(), captured_image_.height()),
        QPointF(0, captured_image_.height())
    });
    const QPolygonF dst_quad({corners_[0], corners_[1], corners_[2], corners_[3]});

    Placement place;
    place.has_quad = is_distorted_ && QTransform::quadToQuad(src_quad, dst_quad, place.xf);
    place.bounds = (is_distorted_ ? dst_quad.boundingRect().toAlignedRect() : dst_rect_.toAlignedRect());
    return place;
}

QImage TransformTool::Reshape(const QImage& image, const Placement& place) {
    const int dw = std::max(1, place.bounds.width());
    const int dh = std::max(1, place.bounds.height());
    if (!place.has_quad && image.size() == QSize(dw, dh)) {
        return image;   // só mudou de lugar: os mesmos bytes
    }
    // Reamostra pré-multiplicado (a cor do vizinho transparente não entra) e em 16 bits por canal: em 8,
    // a cor dos pixels quase transparentes se perderia na ida e volta.
    const QImage source = image.convertToFormat(QImage::Format_RGBA64_Premultiplied);
    if (place.has_quad) {
        const QImage quad = source.transformed(place.xf, Qt::SmoothTransformation);
        if (!quad.isNull()) {
            return quad.convertToFormat(kCaptureFormat);
        }
        // Quadro exatamente degenerado (a alça parou em cima da âncora): a matriz é singular e o
        // Qt devolve imagem nula. Cai no `scaled`, que mantém o resto de conteúdo como 1 px.
    }
    return source.scaled(dw, dh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(kCaptureFormat);
}

RectI TransformTool::FinishConfirm(Canvas& canvas, const Placement& place) {
    const int dx0 = place.bounds.left();
    const int dy0 = place.bounds.top();
    const int dx1 = place.bounds.right();
    const int dy1 = place.bounds.bottom();
    UpdateSelectionAfterConfirm(canvas, is_distorted_, corners_, dx0, dy0, dx1, dy1);

    const RectI result(std::min(src_rect_.x0, dx0),
                       std::min(src_rect_.y0, dy0),
                       std::max(src_rect_.x1, dx1),
                       std::max(src_rect_.y1, dy1));
    is_active_ = false;
    captured_image_ = QImage();
    return result;
}

RectI TransformTool::Confirm(Canvas& canvas) {
    if (!is_active_) {
        return RectI();
    }
    if (IsGroup()) {
        return ConfirmGroup(canvas);
    }
    // Pelo id guardado no começo: a camada ativa pode ter mudado durante o gesto.
    Layer* layer = canvas.FindLayerById(target_layer_id_);

    const Placement place = ComputePlacement();
    const int dx0 = place.bounds.left();
    const int dy0 = place.bounds.top();
    SnapshotTileRegion(layer, RectI(dx0, dy0, place.bounds.right(), place.bounds.bottom()), orig_tiles_,
                       /*only_missing=*/true);

    const QImage scaled = Reshape(captured_image_, place);

    if (layer) {
        BlitImageToLayer(*layer, scaled, dx0, dy0);
        layer->Grid().PruneEmptyTiles();
        if (!captured_mask_.isNull()) {
            PlaceLayerMask(*layer, Reshape(captured_mask_, place),
                           RectI(dx0, dy0, place.bounds.right(), place.bounds.bottom()), planes_);
        }
        layer->BumpRevision();
    }
    captured_mask_ = QImage();
    masked_preview_ = QImage();
    return FinishConfirm(canvas, place);
}

RectI TransformTool::Cancel(Canvas& canvas) {
    if (!is_active_) {
        return RectI();
    }
    if (IsGroup()) {
        return CancelGroup(canvas);
    }

    if (is_pasted_layer_) {
        const int idx = canvas.FindLayerIndexById(pasted_layer_id_);
        if (idx >= 0) {
            canvas.RemoveLayer(static_cast<size_t>(idx));
        }
        is_pasted_layer_ = false;
        pasted_layer_id_ = 0;
    } else {
        Layer* layer = canvas.FindLayerById(target_layer_id_);
        if (layer) {
            // Devolve os ladrilhos guardados no Begin, byte a byte. Recolar `captured_image_`
            // (QImage pré-multiplicada) arredondava a borda semitransparente do desenho.
            RestoreTileSnapshot(*layer, orig_tiles_);
            RestoreLayerPlanes(*layer, planes_);
            layer->BumpRevision();
        }
    }
    captured_mask_ = QImage();
    masked_preview_ = QImage();
    planes_ = TransformPlanes();

    const RectI result = src_rect_;
    is_active_ = false;
    captured_image_ = QImage();
    orig_tiles_.clear();
    return result;
}

QRectF TransformTool::GetHandleRect(TransformHandle handle) const {
    return TransformOverlay::GetHandleRect(handle, corners_, view_zoom_);
}

TransformHandle TransformTool::HitTest(Vec2 pos) const {
    return TransformOverlay::HitTest(pos, corners_, view_zoom_);
}

bool TransformTool::Nudge(double dx, double dy) {
    if (!is_active_ || current_handle_ != TransformHandle::None) {
        return false;
    }
    for (QPointF& corner : corners_) {
        corner += QPointF(dx, dy);
    }
    dst_rect_.translate(dx, dy);
    return true;
}

bool TransformTool::MousePress(Vec2 canvas_pos) {
    if (!is_active_) {
        return false;
    }
    const TransformHandle h = HitTest(canvas_pos);
    if (h == TransformHandle::None) {
        return false;
    }
    current_handle_ = h;
    drag_start_pos_ = canvas_pos;
    drag_start_rect_ = dst_rect_;
    for (int i = 0; i < 4; ++i) {
        drag_start_corners_[i] = corners_[i];
    }
    return true;
}

bool TransformTool::MouseMove(Vec2 canvas_pos, bool keep_aspect, bool ctrl_held) {
    if (!is_active_ || current_handle_ == TransformHandle::None) {
        return false;
    }
    return ApplyTransformDrag(mode_,
                              current_handle_,
                              drag_start_pos_,
                              drag_start_rect_,
                              drag_start_corners_,
                              canvas_pos,
                              keep_aspect,
                              ctrl_held,
                              dst_rect_,
                              corners_,
                              is_distorted_);
}

void TransformTool::MouseRelease() {
    current_handle_ = TransformHandle::None;
}

void TransformTool::DrawOverlay(QPainter& painter, const Canvas&) {
    // O pintor chega em coordenadas de canvas: a escala dele é o zoom da vista (giro e espelho não
    // mudam o tamanho). Guardada para o próximo clique achar as alças onde foram desenhadas.
    SetViewZoom(std::sqrt(std::abs(painter.worldTransform().determinant())));
    auto handle_fn = [this](TransformHandle h) {
        return GetHandleRect(h);
    };
    const QImage& shown = masked_preview_.isNull() ? captured_image_ : masked_preview_;
    TransformOverlay::Draw(painter, is_active_, shown, corners_, dst_rect_, is_distorted_, handle_fn);
}

Qt::CursorShape TransformTool::GetCursor(Vec2 canvas_pos) const {
    if (!is_active_) {
        return Qt::ArrowCursor;
    }
    return TransformOverlay::GetCursor(HitTest(canvas_pos), mode_);
}

} // namespace Draw
