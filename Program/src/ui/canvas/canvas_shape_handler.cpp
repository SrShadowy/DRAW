#include "canvas_shape_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_symmetry_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include <QPainter>
#include <QPolygonF>
#include <algorithm>

namespace Draw {

namespace {

// Arraste menor que isto na TELA é um clique: não desenha.
constexpr double kMinDragScreenPx = 3;
constexpr int kPreviewAlpha = 120;
constexpr double kPreviewLinePx = 1;
constexpr QColor kPreviewLine{74, 144, 226};

const char* HistoryName(ShapeKind kind) {
    switch (kind) {
        case ShapeKind::Line: return DRAW_UI_TEXT("Draw::UiText", "Forma: Linha");
        case ShapeKind::Rectangle: return DRAW_UI_TEXT("Draw::UiText", "Forma: Retângulo");
        case ShapeKind::Ellipse: return DRAW_UI_TEXT("Draw::UiText", "Forma: Elipse");
        case ShapeKind::RoundedRectangle: return DRAW_UI_TEXT("Draw::UiText", "Forma: Retângulo arredondado");
        case ShapeKind::Triangle: return DRAW_UI_TEXT("Draw::UiText", "Forma: Triângulo");
        case ShapeKind::Diamond: return DRAW_UI_TEXT("Draw::UiText", "Forma: Losango");
        case ShapeKind::Polygon: return DRAW_UI_TEXT("Draw::UiText", "Forma: Polígono");
        case ShapeKind::Star: return DRAW_UI_TEXT("Draw::UiText", "Forma: Estrela");
        case ShapeKind::Arrow: return DRAW_UI_TEXT("Draw::UiText", "Forma: Seta");
        case ShapeKind::Heart: return DRAW_UI_TEXT("Draw::UiText", "Forma: Coração");
    }
    return DRAW_UI_TEXT("Draw::UiText", "Forma");
}

// Cor transparente (borracha) aparece na prévia como branco.
QColor PreviewColor(Color32 color) {
    return color.a == 0 ? QColor(255, 255, 255, kPreviewAlpha) : QColor(color.r, color.g, color.b, kPreviewAlpha);
}

Color32 FillColor(const ShapeSettings& settings, Color32 primary, Color32 secondary) {
    return settings.paint == ShapePaint::Both ? secondary : primary;
}

} // namespace

bool CanvasShapeHandler::HandlePointer(CanvasWidget& w, const CanvasPointerEvent& ev) {
    using Action = CanvasPointerEvent::Action;
    CanvasShapeState& state = w.shape_;
    if (w.active_tool_id_ != ToolId::Shape) {
        return false;
    }
    if (ev.action == Action::Press) {
        const Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
        if (!layer || !layer->TakesPaint() || layer->IsLinework() || !w.CoopCanEditActive()) {
            return true;
        }
        state.dragging = true;
        state.start = CanvasSheetGuideHandler::Snap(w, ev.canvas_pos);   // F41h
    }
    if (!state.dragging) {
        return true;
    }
    // Ponta fora da mesa ou botão já solto: o soltar se perdeu, e a forma fica onde estava.
    const bool lifted = ev.action == Action::Move &&
                        (ev.is_tablet ? ev.pressure <= 0 : ev.buttons == Qt::NoButton);
    if (!lifted) {
        state.keep_proportion = w.ModifierHeld(ModifierFunction::TransformKeepAspect, ev.modifiers);
        // Com a proporção presa, quem decide a ponta é ela, não a guia.
        state.cursor = state.keep_proportion ? ev.canvas_pos : CanvasSheetGuideHandler::Snap(w, ev.canvas_pos);
    }
    if (lifted || ev.action == Action::Release) {
        Finish(w);
    }
    w.update();
    return true;
}

bool CanvasShapeHandler::Cancel(CanvasWidget& w) {
    if (!w.shape_.dragging) {
        return false;
    }
    w.shape_.dragging = false;
    w.update();
    return true;
}

void CanvasShapeHandler::SetSettings(CanvasWidget& w, const ShapeSettings& settings) {
    w.shape_.settings = settings;
    w.update();
}

void CanvasShapeHandler::Finish(CanvasWidget& w) {
    CanvasShapeState& state = w.shape_;
    state.dragging = false;
    if (!w.canvas_ || (state.cursor - state.start).Length() * w.ViewportZoom() < kMinDragScreenPx) {
        return;
    }
    const ShapeSettings settings = state.settings;
    const std::vector<Vec2> path =
        ShapePath(settings.kind, ShapeEndsFromDrag(settings, state.start, state.cursor, state.keep_proportion),
                  settings.points);

    CanvasStrokeHandler::PathUnderlay fill;
    if (settings.Fills()) {
        fill = [&w, &path, color = FillColor(settings, w.brush_engine_.ActiveColor(), w.secondary_color_)]() {
            std::unordered_map<uint64_t, TilePtr> old_tiles;
            const auto paint = [&](const std::vector<Vec2>& outline) {
                const RectI dirty = BucketTool::FillShape(*w.canvas_, outline, color, /*antialias=*/true, &old_tiles);
                if (!dirty.IsEmpty()) {
                    w.UpdateCompositeRect(dirty);
                }
            };
            paint(path);
            const SymmetrySettings& symmetry = CanvasSymmetryHandler::Settings(w);   // F41e
            for (const SymmetryCopy& copy : SymmetryCopies(symmetry)) {
                std::vector<Vec2> mirrored;
                mirrored.reserve(path.size());
                for (const Vec2 p : path) {
                    mirrored.push_back(copy.MapPoint(StrokePoint(p, 1.0, 0.0, 0.0), symmetry.center).pos);
                }
                paint(mirrored);
            }
            return old_tiles;
        };
    }
    const std::vector<Vec2> no_stroke;
    // F65: a forma sai inteira, mesmo com o pincel preso à área. O preenchimento não passa pelo pincel, e o
    // contorno pararia na linha sem ele.
    const BrushParams brush = w.brush_engine_.Params();
    BrushParams whole_shape = brush;
    whole_shape.stay_in_area = false;
    w.brush_engine_.SetParams(whole_shape);
    CanvasStrokeHandler::DrawPath(w, settings.Strokes() ? path : no_stroke, HistoryName(settings.kind), fill);
    w.brush_engine_.SetParams(brush);
}

void CanvasShapeHandler::DrawOverlay(QPainter& painter, const CanvasWidget& w) {
    const CanvasShapeState& state = w.shape_;
    if (!state.dragging) {
        return;
    }
    const ShapeSettings& settings = state.settings;
    const ShapeEnds ends = ShapeEndsFromDrag(settings, state.start, state.cursor, state.keep_proportion);
    QPolygonF outline;
    for (const Vec2 p : ShapePath(settings.kind, ends, settings.points)) {
        outline << QPointF(p.x, p.y);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    if (settings.Fills()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(PreviewColor(FillColor(settings, w.brush_engine_.ActiveColor(), w.secondary_color_)));
        painter.drawPolygon(outline);
        painter.setBrush(Qt::NoBrush);
    }
    if (settings.Strokes()) {   // a espessura do pincel, para acertar o tamanho antes de soltar
        painter.setPen(QPen(PreviewColor(w.brush_engine_.ActiveColor()), w.brush_engine_.Params().size,
                            Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(outline);
    }
    QPen line(kPreviewLine, kPreviewLinePx);
    line.setCosmetic(true);
    painter.setPen(line);
    painter.drawPolyline(outline);
    painter.restore();
}

} // namespace Draw
