#include "canvas_auto_shape_redraw.hpp"
#include "canvas_auto_shape_handler.hpp"
#include "canvas_stroke_handler.hpp"
#include "canvas_stroke_present.hpp"
#include "canvas_stroke_queue.hpp"
#include "canvas_widget.hpp"
#include "../../brush/stroke_auto_shape_detail.hpp"
#include "../../net/coop_plane.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <utility>
#include <vector>

namespace Draw {

namespace {

// Tempo entre os pontos da forma desenhada (ms): só o airbrush usa, e fica determinístico.
constexpr double kShapePointIntervalMs = 1;
constexpr double kNsPerMs = 1e6;

CanvasAutoShapeRedraw* g_redraw = nullptr;

// Os ladrilhos de `tiles`, como coordenadas.
std::vector<std::pair<int32_t, int32_t>> TileCoords(const CanvasAutoShapeRedraw::OldTiles& tiles) {
    std::vector<std::pair<int32_t, int32_t>> coords;
    coords.reserve(tiles.size());
    for (const auto& [key, _] : tiles) {
        coords.emplace_back(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
    }
    return coords;
}

bool IsKeyEvent(QEvent::Type type) noexcept {
    return type == QEvent::KeyPress || type == QEvent::KeyRelease || type == QEvent::ShortcutOverride;
}

bool IsModifierKey(int key) noexcept {
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta ||
           key == Qt::Key_AltGr;
}

} // namespace

bool CanvasAutoShapeRedraw::Active(const CanvasWidget& widget) noexcept {
    return g_redraw != nullptr && &g_redraw->widget_ == &widget;
}

void CanvasAutoShapeRedraw::Start(CanvasWidget& widget, Plan plan, const OldTiles& freehand_old) {
    FinishNow();
    g_redraw = new CanvasAutoShapeRedraw(widget, std::move(plan));
    g_redraw->RestoreFreehand(freehand_old);
    const bool may_slice = CanvasStrokeQueue::EnabledFor(widget) && widget.isVisible();
    if (g_redraw->Paint(may_slice ? kStrokeQueueBudgetMs : kStrokeNoBudget)) {
        g_redraw->Complete();
    } else {
        g_redraw->ContinueLater();
    }
}

CanvasAutoShapeRedraw::CanvasAutoShapeRedraw(CanvasWidget& widget, Plan plan)
    : QObject(&widget), widget_(widget), plan_(std::move(plan)), clock_ms_(plan_.start_ms),
      prev_stabilizer_(widget.brush_engine_.StabilizerLevel()), in_room_(widget.CoopInSession()) {
    widget_.brush_engine_.SetStabilizerLevel(0);   // o caminho já é limpo
    if (in_room_) {
        // Entre as fatias outra pessoa pode trocar ou tirar camadas: a forma não muda de camada.
        widget_.brush_engine_.SetTargetLayerId(plan_.layer_id);
    }
    pump_.setInterval(0);
    pump_.callOnTimeout(this, [this]() {
        if (Paint(kStrokeQueueBudgetMs)) {
            Complete();
        }
    });
}

CanvasAutoShapeRedraw::~CanvasAutoShapeRedraw() {
    if (g_redraw == this) {
        g_redraw = nullptr;
    }
}

void CanvasAutoShapeRedraw::RestoreFreehand(const OldTiles& freehand_old) {
    Layer* layer = widget_.canvas_->FindLayerById(plan_.layer_id);
    if (!layer) {
        return;
    }
    SparseGrid& grid = plan_.on_mask ? layer->MaskGrid() : layer->Grid();
    for (const auto& [key, before] : freehand_old) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        shape_old_.emplace(key, grid.SnapshotTile(key));
        if (!before) {
            grid.RemoveTile(tx, ty);
        } else if (Tile* dst = grid.GetOrCreateTile(tx, ty)) {
            *dst = *before;
            dst->MarkDirty();
        }
    }
    if (in_room_) {
        widget_.CoopSubmitTiles(plan_.on_mask ? Coop::MaskPlaneOf(plan_.layer_id) : plan_.layer_id, shape_old_,
                                /*join_previous=*/false);
    }
    widget_.MarkTilesDirty(TileCoords(freehand_old));   // o traço à mão some já na primeira repintura
    widget_.update();
}

bool CanvasAutoShapeRedraw::Paint(double budget_ms) {
    BrushEngine& engine = widget_.brush_engine_;
    Canvas& canvas = *widget_.canvas_;
    const StrokePresentScope present(widget_, engine);   // um carimbo demorado: a tela acompanha
    QElapsedTimer clock;
    clock.start();
    const auto out_of_time = [&]() {
        return budget_ms >= 0 && static_cast<double>(clock.nsecsElapsed()) / kNsPerMs >= budget_ms;
    };
    while (next_point_ < plan_.shape.path.size()) {
        PaintNextPoint();
        ShowPainted();
        if (out_of_time()) {
            return false;
        }
    }
    while (engine.StepStrokePath(canvas)) {   // o que o fim do traço ainda solta
        ShowPainted();
        if (out_of_time()) {
            return false;
        }
    }
    engine.EndStroke(canvas);
    ShowPainted();
    return true;
}

void CanvasAutoShapeRedraw::PaintNextPoint() {
    const std::vector<Vec2>& path = plan_.shape.path;
    BrushEngine& engine = widget_.brush_engine_;
    const size_t i = next_point_++;
    if (i == 0) {
        const StrokePoint first(path.front(), plan_.pressure, 0, 0, clock_ms_);
        engine.BeginStroke(*widget_.canvas_, first);
        SendPoint(first);
        return;
    }
    // Perto do canto os pontos se juntam: o tempo encolhe com eles, senão o sensor de velocidade
    // veria a caneta quase parar ali.
    const double step = (path[i] - path[i - 1]).Length();
    const bool into_corner = step <= AutoShapeDetail::kAutoShapeStepPx / 2;
    clock_ms_ += into_corner ? kShapePointIntervalMs * step / AutoShapeDetail::kAutoShapeStepPx : kShapePointIntervalMs;
    const StrokePoint point(path[i], plan_.pressure, 0, 0, clock_ms_);
    engine.UpdateStroke(*widget_.canvas_, point);
    SendPoint(point);
}

// A sala refaz a forma com os mesmos pontos, como um traço comum.
void CanvasAutoShapeRedraw::SendPoint(const StrokePoint& point) {
    const auto& hooks = widget_.coop_hooks_;
    if (!in_room_) {
        return;
    }
    if (next_point_ > 1) {
        if (hooks.stroke_point) {
            hooks.stroke_point(point);
        }
    } else if (hooks.stroke_begin) {
        const BrushEngine& engine = widget_.brush_engine_;
        BrushParams params = engine.Params();
        params.stabilizer = StabilizerLevel::Off;   // o do motor durante a forma
        hooks.stroke_begin(plan_.layer_id, params, engine.ActiveColor(), point);
    }
}

// Cada passo deixa marcado o que pintou, para a próxima repintura mostrar tudo.
void CanvasAutoShapeRedraw::ShowPainted() {
    const BrushEngine& engine = widget_.brush_engine_;
    if (engine.LastDirtyTiles().empty()) {
        return;
    }
    widget_.pending_dirty_tiles_.MarkRects(engine.LastDirtyTiles(), engine.LastDirtyTileRects());
    widget_.update(widget_.MapCanvasRectToScreen(engine.LastDirtyRect()));
}

void CanvasAutoShapeRedraw::ContinueLater() {
    sliced_ = true;
    // Toda transação avisa antes de alterar um documento: a forma que falta nele termina antes.
    DocumentTransaction::SetBeforeMutationHook(&CanvasStrokeHandler::SettleStrokesOn);
    QCoreApplication::instance()->installEventFilter(this);
    CanvasAutoShapeHandler::NotifyDrawing(widget_, plan_.shape.kind);
    pump_.start();
}

void CanvasAutoShapeRedraw::Complete() {
    g_redraw = nullptr;   // daqui em diante é um passo comum sendo fechado
    pump_.stop();
    if (sliced_) {
        QCoreApplication::instance()->removeEventFilter(this);
    }
    CanvasWidget& w = widget_;
    if (in_room_ && w.coop_hooks_.joined_stroke_end) {
        w.coop_hooks_.joined_stroke_end(plan_.layer_id, w.brush_engine_.StrokeOldTiles());
    }
    // Ladrilhos que só a forma tocou: o "antes" deles é o de antes do traço (o motor guardou).
    for (const auto& [key, tile] : w.brush_engine_.StrokeOldTiles()) {
        shape_old_.try_emplace(key, tile);
    }
    w.brush_engine_.ClearStrokeOldTiles();
    w.brush_engine_.SetStabilizerLevel(prev_stabilizer_);
    w.brush_engine_.SetTargetLayerId(BrushEngine::kActiveLayerTarget);

    DocumentTransaction tx = w.BeginTransaction(kStepName);
    if (plan_.on_mask) {
        tx.AdoptOldMaskTiles(plan_.layer_id, shape_old_);
    } else {
        tx.AdoptOldTiles(plan_.layer_id, shape_old_);
    }
    tx.Commit();
    if (!in_room_) {
        w.CoopSubmitTransaction(tx);   // a sala abriu com a forma pela metade
    }

    w.UpdateCompositeTiles(TileCoords(shape_old_));
    w.viewport_cache_.Invalidate();
    emit w.historyChanged();
    CanvasAutoShapeHandler::NotifyApplied(w, plan_.shape.kind);
    if (sliced_) {
        // O fim do traço já foi avisado, com a forma pela metade: miniaturas e navegador de novo.
        w.update();
        emit w.strokeUpdated();
        emit w.strokeFinished();
    }
    deleteLater();   // pode ter sido chamado de dentro do próprio filtro ou relógio
}

void CanvasAutoShapeRedraw::FinishNow() {
    if (g_redraw != nullptr) {
        g_redraw->Paint(kStrokeNoBudget);
        g_redraw->Complete();
    }
}

void CanvasAutoShapeRedraw::FinishOn(const Canvas& canvas) {
    if (g_redraw != nullptr && g_redraw->widget_.GetCanvas().get() == &canvas) {
        FinishNow();
    }
}

void CanvasAutoShapeRedraw::Abandon(const CanvasWidget& widget) noexcept {
    if (Active(widget)) {
        delete g_redraw;
    }
}

void CanvasAutoShapeRedraw::SettleBefore(const QObject* target, const QEvent& event) {
    if (g_redraw != nullptr && CanvasStrokeQueue::IsOtherInput(g_redraw->widget_, target, event) &&
        !g_redraw->LooksAround(target, event)) {
        FinishNow();
    }
}

bool CanvasAutoShapeRedraw::eventFilter(QObject* target, QEvent* event) {
    SettleBefore(target, *event);
    return false;
}

bool CanvasAutoShapeRedraw::LooksAround(const QObject* target, const QEvent& event) const {
    if (IsKeyEvent(event.type()) && IsModifierKey(static_cast<const QKeyEvent&>(event).key())) {
        return true;
    }
    // Um evento chega primeiro à janela do sistema, depois ao widget e, se ele não o quiser, aos pais
    // dele. Em outro widget, a roda e o Espaço mexem em controles.
    const auto* receiver = target->isWidgetType() ? static_cast<const QWidget*>(target) : nullptr;
    if (receiver && receiver != &widget_ && !receiver->isAncestorOf(&widget_)) {
        return false;
    }
    switch (event.type()) {
        case QEvent::Wheel:
            return true;
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::ShortcutOverride:
            return static_cast<const QKeyEvent&>(event).key() == Qt::Key_Space;   // a mão, segurada
        case QEvent::MouseButtonPress:
        case QEvent::TabletPress:
            // No nível da janela ainda não se sabe em quem é: decide quando chegar ao widget.
            return !receiver || MovesTheView(static_cast<const QSinglePointEvent&>(event));
        default:
            return false;
    }
}

// As mesmas condições de CanvasPointerHandler::ProcessPointerPress para a navegação.
bool CanvasAutoShapeRedraw::MovesTheView(const QSinglePointEvent& press) const {
    if (press.type() == QEvent::MouseButtonPress && press.button() == Qt::MiddleButton) {
        return true;
    }
    const Qt::KeyboardModifiers mods = press.modifiers();
    return press.buttons() == Qt::LeftButton &&
           (widget_.ActiveToolId() == ToolId::Hand || widget_.ModifierHeld(ModifierFunction::Pan, mods) ||
            widget_.ModifierHeld(ModifierFunction::DragZoom, mods) ||
            widget_.ModifierHeld(ModifierFunction::DragRotate, mods));
}

} // namespace Draw
