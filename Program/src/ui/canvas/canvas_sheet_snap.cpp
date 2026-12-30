// F41h — encaixe nas guias e nas margens: seleção retangular, recorte, formas, mover e Ctrl+T.
#include "canvas_sheet_guide_handler.hpp"
#include "canvas_widget.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kStraightFrameEps = 1e-3;   // quadro do Ctrl+T ainda reto, em px

// Caixa do que as camadas têm pintado.
std::optional<SheetBox> ContentBox(const Canvas& canvas, const std::vector<int>& layer_ids) {
    std::optional<SheetBox> box;
    const auto add = [&box](const Layer* layer) {
        const RectI bounds = layer ? layer->Grid().ContentBounds() : RectI();
        if (bounds.IsEmpty()) {
            return;
        }
        const SheetBox own{static_cast<double>(bounds.x0), static_cast<double>(bounds.y0),
                           static_cast<double>(bounds.x1), static_cast<double>(bounds.y1)};
        if (!box) {
            box = own;
            return;
        }
        *box = SheetBox{std::min(box->x0, own.x0), std::min(box->y0, own.y0), std::max(box->x1, own.x1),
                        std::max(box->y1, own.y1)};
    };
    if (layer_ids.empty()) {
        add(canvas.ActiveLayer());
    }
    for (const int id : layer_ids) {
        add(canvas.FindLayerById(id));
    }
    return box;
}

} // namespace

std::optional<SnapLines> CanvasSheetGuideHandler::ActiveLines(const CanvasWidget& w) {
    const CanvasSheetGuideState& state = w.sheet_guides_;
    if (!w.canvas_ || !state.visible || !state.snap) {
        return std::nullopt;
    }
    SnapLines lines = SnapLinesOf(Guides(w), w.canvas_->Width(), w.canvas_->Height(), w.canvas_->DPI());
    if (lines.Empty()) {
        return std::nullopt;
    }
    return lines;
}

Vec2 CanvasSheetGuideHandler::Snap(const CanvasWidget& w, Vec2 canvas_pos) {
    const std::optional<SnapLines> lines = ActiveLines(w);
    return lines ? SnapPoint(*lines, canvas_pos, kSheetGuideSnapPx / w.ViewportZoom()) : canvas_pos;
}

void CanvasSheetGuideHandler::GrabLayers(CanvasWidget& w, const std::vector<int>& layer_ids, Vec2 press) {
    w.sheet_guides_.grab.reset();
    if (!ActiveLines(w)) {
        return;   // sem linha para encaixar, não varre os pixels
    }
    if (const std::optional<SheetBox> box = ContentBox(*w.canvas_, layer_ids)) {
        w.sheet_guides_.grab = CanvasSheetGuideState::Grab{.box = *box, .press = press};
    }
}

void CanvasSheetGuideHandler::GrabTransform(CanvasWidget& w, Vec2 press) {
    w.sheet_guides_.grab.reset();
    const TransformHandle handle = w.transform_tool_.DragHandle();
    if (handle == TransformHandle::None || handle == TransformHandle::Rotate || !ActiveLines(w)) {
        return;
    }
    const QRectF frame = w.transform_tool_.GetBoundingBox();
    CanvasSheetGuideState::Grab grab{.box = {frame.left(), frame.top(), frame.right(), frame.bottom()},
                                     .press = press};
    if (handle != TransformHandle::Move) {
        const auto at = [&w](TransformHandle which) { return w.transform_tool_.GetHandleRect(which).center(); };
        const QPointF top_left = at(TransformHandle::TopLeft);
        const bool straight = std::abs(top_left.y() - at(TransformHandle::TopRight).y()) < kStraightFrameEps &&
                              std::abs(top_left.x() - at(TransformHandle::BottomLeft).x()) < kStraightFrameEps;
        if (!straight || w.transform_tool_.Mode() == TransformMode::Skew) {
            return;   // quadro girado ou inclinado: a borda não corre junto com a guia
        }
        const QPointF grabbed = at(handle);
        grab.whole = false;
        grab.handle = Vec2(grabbed.x(), grabbed.y());
        grab.move_x = handle != TransformHandle::Top && handle != TransformHandle::Bottom;
        grab.move_y = handle != TransformHandle::Left && handle != TransformHandle::Right;
    }
    w.sheet_guides_.grab = grab;
}

Vec2 CanvasSheetGuideHandler::SnapGrab(const CanvasWidget& w, Vec2 canvas_pos) {
    const std::optional<CanvasSheetGuideState::Grab>& grab = w.sheet_guides_.grab;
    const std::optional<SnapLines> lines = grab ? ActiveLines(w) : std::nullopt;
    if (!lines) {
        return canvas_pos;
    }
    const double reach = kSheetGuideSnapPx / w.ViewportZoom();
    const Vec2 moved = canvas_pos - grab->press;
    if (grab->whole) {
        const SheetBox box{grab->box.x0 + moved.x, grab->box.y0 + moved.y, grab->box.x1 + moved.x,
                           grab->box.y1 + moved.y};
        return canvas_pos + SnapBoxDelta(*lines, box, reach);
    }
    const Vec2 handle = grab->handle + moved;
    const Vec2 delta = SnapPoint(*lines, handle, reach) - handle;
    return Vec2(canvas_pos.x + (grab->move_x ? delta.x : 0), canvas_pos.y + (grab->move_y ? delta.y : 0));
}

} // namespace Draw
