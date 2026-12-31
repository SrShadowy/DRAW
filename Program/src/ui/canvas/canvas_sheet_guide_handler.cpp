#include "canvas_sheet_guide_handler.hpp"
#include "canvas_guide_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_readout.hpp"
#include "canvas_widget.hpp"
#include "../common/ui_text.hpp"
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr QColor kGuideColor{0, 170, 220};
constexpr QColor kCutColor{220, 60, 120};
constexpr QColor kSafeColor{70, 130, 230};
constexpr QColor kMiddleColor{255, 130, 0};
constexpr int kMiddleLinePx = 2;        // guia travada no meio: mais grossa
constexpr double kMiddleMarkPx = 14;    // marca do meio nas bordas da folha, em px de tela
constexpr int kRulerInsetParts = 4;     // as alças da régua ficam a um quarto da folha, longe da borda
constexpr double kAxisAlignedEps = 1e-6;

QPen LinePen(const QColor& color, Qt::PenStyle style = Qt::SolidLine) {
    QPen pen(color, 1, style);
    pen.setCosmetic(true);
    return pen;
}

// O retângulo da folha (e em volta dela) que a vista mostra, em px do canvas.
QRectF VisibleArea(const CanvasWidget& w) {
    QPolygonF corners;
    for (const QPointF& p : {QPointF(0, 0), QPointF(w.width(), 0), QPointF(w.width(), w.height()),
                             QPointF(0, w.height())}) {
        const Vec2 at = w.MapScreenToCanvas(p);
        corners << QPointF(at.x, at.y);
    }
    return corners.boundingRect();
}

void DrawGuide(QPainter& painter, SheetAxis axis, double at, const QRectF& area) {
    if (axis == SheetAxis::Vertical) {
        painter.drawLine(QPointF(at, area.top()), QPointF(at, area.bottom()));
    } else {
        painter.drawLine(QPointF(area.left(), at), QPointF(area.right(), at));
    }
}

void DrawBox(QPainter& painter, const std::optional<SheetBox>& box, const QPen& pen) {
    if (box) {
        painter.setPen(pen);
        painter.drawRect(QRectF(QPointF(box->x0, box->y0), QPointF(box->x1, box->y1)));
    }
}

// Inteiro, como toda guia.
double SheetMiddle(const Canvas& sheet, SheetAxis axis) {
    const double size = axis == SheetAxis::Vertical ? sheet.Width() : sheet.Height();
    return std::round(size / 2);
}

// Um risco curto em cada ponta do meio da folha: mostra para onde levar a guia.
void DrawMiddleMarks(QPainter& painter, SheetAxis axis, const Canvas& sheet, double zoom) {
    const double at = SheetMiddle(sheet, axis);
    const double end = axis == SheetAxis::Vertical ? sheet.Height() : sheet.Width();
    const double mark = std::min(kMiddleMarkPx / zoom, end / 2);
    DrawGuide(painter, axis, at, QRectF(0, 0, mark, mark));
    DrawGuide(painter, axis, at, QRectF(end - mark, end - mark, mark, mark));
}

bool TouchesGuides(ToolId tool) noexcept {
    return tool == ToolId::Move || tool == ToolId::Ruler;
}

} // namespace

const CanvasSheetGuideState& CanvasSheetGuideHandler::State(const CanvasWidget& w) {
    return w.sheet_guides_;
}

const SheetGuides& CanvasSheetGuideHandler::Guides(const CanvasWidget& w) {
    static const SheetGuides none;
    const auto it = w.sheet_guides_.documents.find(w.canvas_);
    return it == w.sheet_guides_.documents.end() ? none : it->second;
}

SheetGuides* CanvasSheetGuideHandler::Edit(CanvasWidget& w) {
    if (!w.canvas_) {
        return nullptr;
    }
    std::erase_if(w.sheet_guides_.documents, [](const auto& entry) { return entry.first.expired(); });
    return &w.sheet_guides_.documents[w.canvas_];
}

void CanvasSheetGuideHandler::Changed(CanvasWidget& w) {
    w.update();
    emit w.sheetGuidesChanged();
}

void CanvasSheetGuideHandler::SetOptions(CanvasWidget& w, bool visible, bool snap) {
    CanvasSheetGuideState& state = w.sheet_guides_;
    if (state.visible != visible || state.snap != snap) {
        state.visible = visible;
        state.snap = snap;
        Changed(w);
    }
}

void CanvasSheetGuideHandler::SetVisible(CanvasWidget& w, bool on) {
    SetOptions(w, on, w.sheet_guides_.snap);
}

void CanvasSheetGuideHandler::SetLocked(CanvasWidget& w, bool on) {
    if (w.sheet_guides_.locked != on) {
        w.sheet_guides_.locked = on;
        Changed(w);
    }
}

void CanvasSheetGuideHandler::SetSnap(CanvasWidget& w, bool on) {
    SetOptions(w, w.sheet_guides_.visible, on);
}

void CanvasSheetGuideHandler::SetMargins(CanvasWidget& w, const SheetMargins& margins) {
    SheetGuides* guides = Edit(w);
    if (guides && margins.Valid() && guides->margins != margins) {
        guides->margins = margins;
        Changed(w);
    }
}

void CanvasSheetGuideHandler::AddAtCenter(CanvasWidget& w, SheetAxis axis) {
    SheetGuides* guides = Edit(w);
    if (!guides) {
        return;
    }
    std::vector<double>& lines = guides->Lines(axis);
    const double center = SheetMiddle(*w.canvas_, axis);
    if (std::find(lines.begin(), lines.end(), center) == lines.end()) {
        lines.push_back(center);
    }
    w.sheet_guides_.visible = true;   // guia nova escondida pareceria que nada aconteceu
    Changed(w);
}

void CanvasSheetGuideHandler::ClearLines(CanvasWidget& w) {
    if (SheetGuides* guides = Edit(w)) {
        guides->vertical.clear();
        guides->horizontal.clear();
        Changed(w);
    }
}

void CanvasSheetGuideHandler::Remove(CanvasWidget& w, Hit guide) {
    SheetGuides* guides = Edit(w);
    if (!guides || guide.index >= guides->Lines(guide.axis).size()) {
        return;
    }
    std::vector<double>& lines = guides->Lines(guide.axis);
    lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(guide.index));
    Changed(w);
    w.UpdateCursorShape();
}

void CanvasSheetGuideHandler::TurnIntoRuler(CanvasWidget& w, Hit guide) {
    const std::vector<double>& lines = Guides(w).Lines(guide.axis);
    if (!w.canvas_ || guide.index >= lines.size()) {
        return;
    }
    const double at = lines[guide.index];
    const bool upright = guide.axis == SheetAxis::Vertical;
    const double length = upright ? w.canvas_->Height() : w.canvas_->Width();
    const auto point = [at, upright](double along) { return upright ? Vec2(at, along) : Vec2(along, at); };
    CanvasGuideHandler::PlaceRuler(w, point(length / kRulerInsetParts), point(length - length / kRulerInsetParts));
    Remove(w, guide);
}

void CanvasSheetGuideHandler::BeginPull(CanvasWidget& w, SheetAxis axis) {
    if (!w.canvas_) {
        return;
    }
    w.sheet_guides_.drag = CanvasSheetGuideState::Drag{.axis = axis};
}

void CanvasSheetGuideHandler::DragTo(CanvasWidget& w, QPointF view_pos) {
    std::optional<CanvasSheetGuideState::Drag>& drag = w.sheet_guides_.drag;
    if (!drag) {
        return;
    }
    const Vec2 at = w.MapScreenToCanvas(view_pos);
    drag->at = std::round(drag->axis == SheetAxis::Vertical ? at.x : at.y);
    const double middle = w.canvas_ ? SheetMiddle(*w.canvas_, drag->axis) : drag->at;
    drag->centered = w.canvas_ && w.sheet_guides_.snap &&
                     std::abs(drag->at - middle) <= kSheetGuideSnapPx / w.ViewportZoom();
    if (drag->centered) {
        drag->at = middle;
    }
    drag->screen = view_pos;
    drag->outside = !QRectF(w.rect()).contains(view_pos);
    w.update();
}

void CanvasSheetGuideHandler::EndDrag(CanvasWidget& w) {
    const std::optional<CanvasSheetGuideState::Drag> drag = std::exchange(w.sheet_guides_.drag, std::nullopt);
    SheetGuides* guides = drag ? Edit(w) : nullptr;
    if (!guides) {
        return;
    }
    std::vector<double>& lines = guides->Lines(drag->axis);
    if (drag->index && *drag->index < lines.size()) {
        if (drag->outside) {
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(*drag->index));
        } else {
            lines[*drag->index] = drag->at;
        }
    } else if (!drag->index && !drag->outside) {
        lines.push_back(drag->at);
        w.sheet_guides_.visible = true;
    }
    Changed(w);
    w.UpdateCursorShape();
}

bool CanvasSheetGuideHandler::CancelDrag(CanvasWidget& w) {
    if (!w.sheet_guides_.drag) {
        return false;
    }
    w.sheet_guides_.drag.reset();
    w.UpdateCursorShape();
    w.update();
    return true;
}

std::optional<CanvasSheetGuideHandler::Hit> CanvasSheetGuideHandler::HitTest(const CanvasWidget& w,
                                                                             Vec2 canvas_pos) {
    const CanvasSheetGuideState& state = w.sheet_guides_;
    if (!state.visible || state.locked || !TouchesGuides(w.active_tool_id_) || w.transform_tool_.IsActive()) {
        return std::nullopt;
    }
    const SheetGuides& guides = Guides(w);
    std::optional<Hit> best;
    double best_distance = kSheetGuideGrabPx / w.ViewportZoom();
    for (const SheetAxis axis : {SheetAxis::Vertical, SheetAxis::Horizontal}) {
        const double value = axis == SheetAxis::Vertical ? canvas_pos.x : canvas_pos.y;
        const std::vector<double>& lines = guides.Lines(axis);
        for (size_t i = 0; i < lines.size(); ++i) {
            const double distance = std::abs(lines[i] - value);
            if (distance <= best_distance) {
                best_distance = distance;
                best = Hit{axis, i};
            }
        }
    }
    return best;
}

bool CanvasSheetGuideHandler::HandlePointer(CanvasWidget& w, const CanvasPointerEvent& ev) {
    using Action = CanvasPointerEvent::Action;
    const QPointF view_pos(ev.screen_pos.x, ev.screen_pos.y);
    if (ev.action == Action::Press) {
        const std::optional<Hit> hit = HitTest(w, ev.canvas_pos);
        if (!hit) {
            return false;
        }
        w.sheet_guides_.drag = CanvasSheetGuideState::Drag{.axis = hit->axis, .index = hit->index};
        SetDragCursor(w, hit->axis);
        DragTo(w, view_pos);
        return true;
    }
    if (!w.sheet_guides_.drag) {
        // Com a Régua, o movimento não passa por UpdateCursorShape: o cursor da guia sai daqui.
        if (ev.action == Action::Move && w.active_tool_id_ == ToolId::Ruler && !Guides(w).Empty()) {
            w.UpdateCursorShape();
        }
        return false;
    }
    // Ponta fora da mesa ou botão já solto: o soltar se perdeu, e a guia fica onde estava.
    const bool lifted = ev.action == Action::Move &&
                        (ev.is_tablet ? ev.pressure <= 0 : ev.buttons == Qt::NoButton);
    if (!lifted) {
        DragTo(w, view_pos);
    }
    if (lifted || ev.action == Action::Release) {
        EndDrag(w);
    }
    return true;
}

void CanvasSheetGuideHandler::SetDragCursor(CanvasWidget& w, SheetAxis axis) {
    // Guia em pé NA TELA anda para os lados (a vista pode estar girada).
    const bool upright_view = std::abs(std::cos(w.ViewportRotation())) >= std::abs(std::sin(w.ViewportRotation()));
    const bool upright_line = (axis == SheetAxis::Vertical) == upright_view;
    w.setCursor(upright_line ? Qt::SplitHCursor : Qt::SplitVCursor);
}

bool CanvasSheetGuideHandler::ApplyHoverCursor(CanvasWidget& w) {
    if (w.sheet_guides_.drag) {
        SetDragCursor(w, w.sheet_guides_.drag->axis);
        return true;
    }
    if (w.move_tool_.IsActive()) {
        return false;
    }
    const std::optional<Hit> hit = HitTest(w, w.cursor_canvas_pos_);
    if (hit) {
        SetDragCursor(w, hit->axis);
    }
    return hit.has_value();
}

void CanvasSheetGuideHandler::FollowSheet(CanvasWidget& w, const CropCanvasData& change, bool undo) {
    if (Guides(w).Empty()) {
        return;
    }
    const SheetChange forward{.shift_x = static_cast<double>(change.shift_x),
                              .shift_y = static_cast<double>(change.shift_y),
                              .turn = change.turn,
                              .old_width = change.old_width,
                              .old_height = change.old_height};
    ApplySheetChange(*Edit(w), undo ? InverseOf(forward) : forward);
    Changed(w);
}

void CanvasSheetGuideHandler::FollowShift(CanvasWidget& w, const std::shared_ptr<Canvas>& document, double dx,
                                          double dy) {
    const auto it = w.sheet_guides_.documents.find(document);
    if (it != w.sheet_guides_.documents.end()) {
        ApplySheetChange(it->second, SheetChange{.shift_x = dx, .shift_y = dy});
        Changed(w);
    }
}

void CanvasSheetGuideHandler::FollowHistoryStep(CanvasWidget& w, bool undo) {
    // O passo que acabou de ser desfeito é o próximo a refazer, e vice-versa.
    const std::vector<HistoryItem>& items = undo ? w.History().RedoItems() : w.History().UndoItems();
    if (!items.empty() && items.back().crop_data) {
        FollowSheet(w, *items.back().crop_data, undo);
    }
}

void CanvasSheetGuideHandler::DrawOverlay(QPainter& painter, const CanvasWidget& w) {
    const CanvasSheetGuideState& state = w.sheet_guides_;
    const SheetGuides& guides = Guides(w);
    if (!w.canvas_ || (!state.drag && (!state.visible || guides.Empty()))) {
        return;
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    // Em ângulo reto a linha é nítida sem suavização; girada, sem ela vira escada.
    const double quarter = std::sin(2 * w.ViewportRotation());
    painter.setRenderHint(QPainter::Antialiasing, std::abs(quarter) > kAxisAlignedEps);
    const QRectF area = VisibleArea(w);
    if (state.visible) {
        const MarginLines margins =
            MarginLinesOf(guides.margins, w.canvas_->Width(), w.canvas_->Height(), w.canvas_->DPI());
        DrawBox(painter, margins.cut, LinePen(kCutColor));
        DrawBox(painter, margins.safe, LinePen(kSafeColor));
        painter.setPen(LinePen(kGuideColor));
        for (const SheetAxis axis : {SheetAxis::Vertical, SheetAxis::Horizontal}) {
            const std::vector<double>& lines = guides.Lines(axis);
            for (size_t i = 0; i < lines.size(); ++i) {
                const bool dragged = state.drag && state.drag->axis == axis && state.drag->index == i;
                if (!dragged) {
                    DrawGuide(painter, axis, lines[i], area);
                }
            }
        }
    }
    if (state.drag && !state.drag->outside) {
        QPen pen = LinePen(kMiddleColor);
        pen.setWidth(kMiddleLinePx);
        painter.setPen(pen);
        DrawMiddleMarks(painter, state.drag->axis, *w.canvas_, w.ViewportZoom());
        if (!state.drag->centered) {
            painter.setPen(LinePen(kGuideColor));
        }
        DrawGuide(painter, state.drag->axis, state.drag->at, area);
    }
    painter.restore();
}

void CanvasSheetGuideHandler::DrawReadout(QPainter& painter, const CanvasWidget& w) {
    const std::optional<CanvasSheetGuideState::Drag>& drag = w.sheet_guides_.drag;
    if (!drag || drag->outside) {
        return;
    }
    const QString axis = drag->axis == SheetAxis::Vertical ? QStringLiteral("X") : QStringLiteral("Y");
    const QString text = drag->centered ? UiText::tr("%1: %2 px (meio da folha)") : UiText::tr("%1: %2 px");
    DrawReadoutLabel(painter, drag->screen.toPoint() + QPoint(0, kReadoutGapPx), w.size(),
                     text.arg(axis).arg(static_cast<int>(drag->at)));
}

} // namespace Draw
