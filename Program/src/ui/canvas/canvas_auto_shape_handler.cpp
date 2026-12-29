#include "canvas_auto_shape_handler.hpp"
#include "canvas_busy_overlay.hpp"
#include "canvas_stroke_present.hpp"
#include "canvas_widget.hpp"
#include "../../brush/stroke_auto_shape.hpp"
#include "../common/ui_text.hpp"
#include "../../core/base/ui_text_mark.hpp"

#include <algorithm>
#include <vector>

namespace Draw {

namespace {

// Raio da "caneta parada" na TELA (o tremor da mão não depende do zoom).
constexpr double kHoldRadiusScreenPx = 4;
// Tempo entre os pontos da forma desenhada (ms): só o airbrush usa, e fica determinístico.
constexpr double kShapePointIntervalMs = 1;
// Quanto o "Aplicado" fica no overlay.
constexpr int kAppliedNoticeMs = 1500;

QString ShapeName(AutoShapeKind kind) {
    switch (kind) {
        case AutoShapeKind::Line: return UiText::tr("Reta");
        case AutoShapeKind::Ellipse: return UiText::tr("Elipse");
        case AutoShapeKind::Circle: return UiText::tr("Círculo");
        case AutoShapeKind::Rectangle: return UiText::tr("Retângulo");
        case AutoShapeKind::Square: return UiText::tr("Quadrado");
        case AutoShapeKind::Triangle: return UiText::tr("Triângulo");
        case AutoShapeKind::Quadrilateral: return UiText::tr("Quadrilátero");
        case AutoShapeKind::None: break;
    }
    return {};
}

// O overlay é compartilhado (autosave, coop): a forma só aparece se ele estiver livre ou já for dela.
CanvasBusyOverlay* FreeOverlay(CanvasWidget& w) {
    CanvasBusyOverlay* overlay = w.BusyOverlay();
    if (!overlay || (overlay->IsBusy() && overlay->Source() != BusySource::AutoShape)) {
        return nullptr;
    }
    return overlay;
}

// O caminho até a cauda parada (a mesma conta do soltar).
std::vector<Vec2> PathBeforeTail(const std::vector<StrokePoint>& points, size_t tail_begin) {
    std::vector<Vec2> path;
    path.reserve(tail_begin + 1);
    for (size_t i = 0; i <= tail_begin && i < points.size(); ++i) {
        path.push_back(points[i].pos);
    }
    return path;
}

double MedianPressure(const std::vector<StrokePoint>& points, size_t count) {
    std::vector<double> pressures;
    pressures.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        pressures.push_back(points[i].pressure);
    }
    const auto middle = pressures.begin() + static_cast<std::ptrdiff_t>(count / 2);
    std::nth_element(pressures.begin(), middle, pressures.end());
    return pressures[count / 2];
}

// Estado atual dos tiles do traço (o "antes" da forma) e volta o grid para antes do traço.
CanvasAutoShapeHandler::OldTiles RestoreFreehand(SparseGrid& grid,
                                                 const CanvasAutoShapeHandler::OldTiles& freehand_old) {
    CanvasAutoShapeHandler::OldTiles current;
    for (const auto& [key, before] : freehand_old) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        current.emplace(key, grid.SnapshotTile(key));
        if (!before) {
            grid.RemoveTile(tx, ty);
        } else if (Tile* dst = grid.GetOrCreateTile(tx, ty)) {
            *dst = *before;
            dst->MarkDirty();
        }
    }
    return current;
}

// Os ladrilhos de `tiles`, como coordenadas.
std::vector<std::pair<int32_t, int32_t>> TileCoords(const CanvasAutoShapeHandler::OldTiles& tiles) {
    std::vector<std::pair<int32_t, int32_t>> coords;
    coords.reserve(tiles.size());
    for (const auto& [key, _] : tiles) {
        coords.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    }
    return coords;
}

// A forma com o mesmo pincel, sem estabilizador (o caminho já é limpo), pressão constante. É um
// traço inteiro pintado de uma vez: com pincel pesado a tela acompanha (StrokePresentScope), e
// cada passo deixa marcado o que pintou para a repintura do meio mostrar tudo.
void DrawShapeStroke(CanvasWidget& w, BrushEngine& engine, Canvas& canvas, const AutoShape& shape, double pressure,
                     double start_ms) {
    const int prev_stabilizer = engine.StabilizerLevel();
    engine.SetStabilizerLevel(0);
    const StrokePresentScope present(w, engine);
    double t = start_ms;
    engine.BeginStroke(canvas, StrokePoint(shape.path.front(), pressure, 0, 0, t));
    w.MarkTilesDirty(engine.LastDirtyTiles());
    for (size_t i = 1; i < shape.path.size(); ++i) {
        t += kShapePointIntervalMs;
        engine.UpdateStroke(canvas, StrokePoint(shape.path[i], pressure, 0, 0, t));
        w.MarkTilesDirty(engine.LastDirtyTiles());
    }
    engine.EndStroke(canvas);
    w.MarkTilesDirty(engine.LastDirtyTiles());
    engine.SetStabilizerLevel(prev_stabilizer);
}

} // namespace

void CanvasAutoShapeHandler::RecordPoint(CanvasWidget& w, const StrokePoint& point, bool first) {
    if (first) {
        w.auto_shape_.points.clear();
    }
    if (!w.auto_shape_.settings.enabled) {
        return;
    }
    w.auto_shape_.points.push_back(point);
    const double radius = kHoldRadiusScreenPx / w.ViewportZoom();
    if (first || (point.pos - w.auto_shape_.hint.anchor).Length() > radius) {
        RestartHint(w, point.pos);   // andou: a contagem do aviso recomeça
    }
}

void CanvasAutoShapeHandler::RestartHint(CanvasWidget& w, Vec2 anchor) {
    AutoShapeHint& hint = w.auto_shape_.hint;
    if (!hint.connected) {
        hint.timer.setSingleShot(true);
        QObject::connect(&hint.timer, &QTimer::timeout, &w, [&w]() { OnHintTimer(w); });
        hint.connected = true;
    }
    if (hint.phase != 0) {
        HideHint(w);
    }
    hint.anchor = anchor;
    hint.timer.start(w.auto_shape_.settings.hold_ms / 2);
}

void CanvasAutoShapeHandler::OnHintTimer(CanvasWidget& w) {
    AutoShapeHint& hint = w.auto_shape_.hint;
    if (!w.brush_engine_.IsInStroke() || !w.auto_shape_.settings.enabled) {
        HideHint(w);
        return;
    }
    CanvasBusyOverlay* overlay = FreeOverlay(w);
    if (hint.phase == 0) {
        if (overlay) {
            overlay->ShowBusy(UiText::tr("Identificando forma..."), BusySource::AutoShape);
        }
        hint.phase = 1;
        hint.timer.start(w.auto_shape_.settings.hold_ms - w.auto_shape_.settings.hold_ms / 2);
        return;
    }
    const double radius = kHoldRadiusScreenPx / w.ViewportZoom();
    const HeldTail tail = FindHeldTail(w.auto_shape_.points, 0, radius);
    const AutoShape shape = RecognizeAutoShape(PathBeforeTail(w.auto_shape_.points, tail.begin));
    if (overlay) {
        if (shape.kind == AutoShapeKind::None) {
            overlay->ShowNotice(UiText::tr("Nenhuma forma reconhecida"), BusyTone::Warning, 0,
                                BusySource::AutoShape);
        } else {
            overlay->ShowNotice(ShapeName(shape.kind) + UiText::tr(" — solte para aplicar"), BusyTone::Info, 0,
                                BusySource::AutoShape);
        }
    }
    hint.phase = 2;
}

void CanvasAutoShapeHandler::HideHint(CanvasWidget& w) {
    AutoShapeHint& hint = w.auto_shape_.hint;
    hint.timer.stop();
    if (hint.phase != 0) {
        if (CanvasBusyOverlay* overlay = w.BusyOverlay()) {
            overlay->HideBusyFor(BusySource::AutoShape);
        }
    }
    hint.phase = 0;
}

CanvasAutoShapeHandler::OldTiles CanvasAutoShapeHandler::CaptureFreehandOldTiles(const CanvasWidget& w) {
    if (!w.auto_shape_.settings.enabled) {
        return {};
    }
    return w.brush_engine_.StrokeOldTiles();
}

bool CanvasAutoShapeHandler::TryApply(CanvasWidget& w, double release_ms, const OldTiles& freehand_old) {
    HideHint(w);
    std::vector<StrokePoint> points = std::move(w.auto_shape_.points);
    w.auto_shape_.points.clear();
    Layer* layer = w.canvas_ ? w.canvas_->ActiveLayer() : nullptr;
    if (!w.auto_shape_.settings.enabled || !layer || freehand_old.empty() || points.size() < 2) {
        return false;
    }
    const HeldTail tail = FindHeldTail(points, release_ms, kHoldRadiusScreenPx / w.ViewportZoom());
    if (tail.held_ms < w.auto_shape_.settings.hold_ms) {
        return false;
    }
    const AutoShape shape = RecognizeAutoShape(PathBeforeTail(points, tail.begin));
    if (shape.kind == AutoShapeKind::None) {
        return false;
    }

    OldTiles shape_old = RestoreFreehand(layer->Grid(), freehand_old);
    w.MarkTilesDirty(TileCoords(freehand_old));   // o traço à mão some já na primeira repintura
    w.update();
    DrawShapeStroke(w, w.brush_engine_, *w.canvas_, shape, MedianPressure(points, tail.begin + 1),
                    points.front().timestamp);
    // Tiles que só a forma tocou: o "antes" deles é o de antes do traço (o motor guardou).
    for (const auto& [key, tile] : w.brush_engine_.StrokeOldTiles()) {
        shape_old.try_emplace(key, tile);
    }
    w.brush_engine_.ClearStrokeOldTiles();

    DocumentTransaction tx = w.BeginTransaction(DRAW_UI_TEXT("Draw::UiText", "Forma Automática"));
    tx.AdoptOldTiles(layer->Id(), shape_old);
    tx.Commit();
    w.CoopSubmitTransaction(tx);

    w.UpdateCompositeTiles(TileCoords(shape_old));
    w.viewport_cache_.Invalidate();
    emit w.historyChanged();
    if (CanvasBusyOverlay* overlay = FreeOverlay(w)) {
        overlay->ShowNotice(UiText::tr("Aplicado: ") + ShapeName(shape.kind), BusyTone::Info, kAppliedNoticeMs,
                            BusySource::AutoShape);
    }
    return true;
}

} // namespace Draw
