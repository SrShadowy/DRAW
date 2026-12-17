#include "canvas_liquify_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/layers/layer_tree.hpp"
#include <QTimer>

namespace Draw {

namespace {

constexpr char kCoopEditName[] = "Liquify";

// A pressão que vira força: a da caneta passa pela curva das Preferências; o mouse vale 1.
[[nodiscard]] double GesturePressure(const CanvasWidget& w, const CanvasPointerEvent& ev) noexcept {
    return ev.is_tablet ? ApplyPressureCurve(w.GetInputSettings().pressure_curve, ev.pressure) : 1;
}

// As camadas do gesto. F22c: as mesmas de mover e transformar (F39a): a ativa, as marcadas no
// painel e, onde uma delas é pasta, tudo o que está dentro. Só raster desbloqueada; Linework fica
// de fora e camada oculta dentro do grupo deforma junto, para voltar alinhada. Sem pasta nem
// seleção múltipla, é a camada ativa, se aceita liquify e está à mostra.
[[nodiscard]] std::vector<int> TargetLayerIds(const CanvasWidget& w, const Canvas& canvas) {
    std::vector<int> group = CanvasSelectionHandler::GestureTargets(w);
    if (!group.empty()) {
        return group;
    }
    const Layer* active = canvas.ActiveLayer();
    if (!LiquifySession::Accepts(active) || !IsLayerEffectivelyVisible(canvas, *active)) {
        return {};
    }
    return {active->Id()};
}

// Empurrar só age com movimento; os outros modos seguem agindo com o ponteiro parado.
[[nodiscard]] bool ActsWhileStill(LiquifyMode mode) noexcept {
    return mode != LiquifyMode::Push;
}

} // namespace

CanvasLiquifyState::~CanvasLiquifyState() {
    if (hooked) {
        hooked->SetBeforeChangeHook({});
    }
}

void CanvasLiquifyHandler::SetBrush(CanvasWidget& w, const LiquifyBrush& brush) {
    w.liquify_.brush = brush;
}

const LiquifyBrush& CanvasLiquifyHandler::Brush(const CanvasWidget& w) {
    return w.liquify_.brush;
}

bool CanvasLiquifyHandler::IsSessionOpen(const CanvasWidget& w) {
    return w.liquify_.session.IsActive();
}

const LiquifySession& CanvasLiquifyHandler::Session(const CanvasWidget& w) {
    return w.liquify_.session;
}

bool CanvasLiquifyHandler::OpenSession(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    const std::vector<int> targets = TargetLayerIds(w, *w.canvas_);
    if (state.session.IsActive() && state.session.LayerIds() != targets) {
        Apply(w);   // as camadas mudaram: a sessão anterior vira o passo dela
    }
    if (state.session.IsActive()) {
        return true;
    }
    if (targets.empty() || !state.session.Begin(*w.canvas_, targets)) {
        return false;
    }
    // Outro caminho que mexa no documento com a sessão aberta faz o histórico avisar antes: a
    // sessão grava o passo dela primeiro, com o que guardou (as camadas já podem ter mudado).
    state.hooked = w.HistoryShared();
    CanvasWidget* widget = &w;
    HistoryManager* history = state.hooked.get();
    history->SetBeforeChangeHook([widget, history]() {
        StopDwell(*widget);
        widget->liquify_.hooked.reset();
        widget->liquify_.session.ApplyDetached(*history);
    });
    return true;
}

void CanvasLiquifyHandler::CloseHook(CanvasWidget& w) {
    if (w.liquify_.hooked) {
        w.liquify_.hooked->SetBeforeChangeHook({});
        w.liquify_.hooked.reset();
    }
}

void CanvasLiquifyHandler::StartDwell(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!ActsWhileStill(state.brush.mode)) {
        return;
    }
    if (!state.dwell_timer) {
        state.dwell_timer = new QTimer(&w);
        CanvasWidget* widget = &w;
        QObject::connect(state.dwell_timer, &QTimer::timeout, widget, [widget]() {
            CanvasLiquifyState& live = widget->liquify_;
            if (!live.session.InGesture() || !widget->canvas_) {
                StopDwell(*widget);
                return;
            }
            Refresh(*widget, live.session.Dwell(*widget->canvas_, live.brush, live.pressure));
        });
    }
    state.dwell_timer->start(kLiquifyDwellIntervalMs);
}

void CanvasLiquifyHandler::StopDwell(CanvasWidget& w) {
    if (w.liquify_.dwell_timer) {
        w.liquify_.dwell_timer->stop();
    }
}

void CanvasLiquifyHandler::Refresh(CanvasWidget& w, const RectI& dirty) {
    if (dirty.IsEmpty()) {
        return;
    }
    w.UpdateCompositeRect(dirty);
    const QRect screen = w.MapCanvasRectToScreen(dirty);
    if (screen.isEmpty()) {
        w.update();
    } else {
        w.update(screen);
    }
    emit w.strokeUpdated();
}

bool CanvasLiquifyHandler::Press(CanvasWidget& w, const CanvasPointerEvent& ev) {
    if (!w.canvas_) {
        return true;
    }
    // F22d: sem mensagem própria na sala, a ferramenta fica travada lá.
    if (w.CoopBlocksEdit(kCoopEditName)) {
        return true;
    }
    if (!OpenSession(w)) {
        return true;
    }
    CanvasLiquifyState& state = w.liquify_;
    state.brush.size_px = w.brush_engine_.Params().size;
    state.pressure = GesturePressure(w, ev);
    Refresh(w, state.session.Press(*w.canvas_, state.brush, ev.canvas_pos, state.pressure));
    StartDwell(w);
    return true;
}

bool CanvasLiquifyHandler::Move(CanvasWidget& w, const CanvasPointerEvent& ev) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.InGesture() || !w.canvas_) {
        return false;   // só passando o ponteiro: o anel do cursor segue pelo caminho de sempre
    }
    state.pressure = GesturePressure(w, ev);
    Refresh(w, state.session.Move(*w.canvas_, state.brush, ev.canvas_pos, state.pressure));
    return true;
}

void CanvasLiquifyHandler::EndGesture(CanvasWidget& w) {
    StopDwell(w);
    if (!w.liquify_.session.InGesture()) {
        return;
    }
    w.liquify_.session.Release();
    emit w.strokeFinished();
}

bool CanvasLiquifyHandler::HandlePointer(CanvasWidget& w, const CanvasPointerEvent& ev) {
    if (w.active_tool_id_ != ToolId::Liquify) {
        return false;
    }
    switch (ev.action) {
        case CanvasPointerEvent::Action::Press:
            return Press(w, ev);
        case CanvasPointerEvent::Action::Move:
            return Move(w, ev);
        case CanvasPointerEvent::Action::Release:
            EndGesture(w);
            return true;
    }
    return false;
}

bool CanvasLiquifyHandler::HandleKey(CanvasWidget& w, int key) {
    if (!IsSessionOpen(w)) {
        return false;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        return Apply(w);
    }
    if (key == Qt::Key_Escape) {
        return Cancel(w);
    }
    return false;
}

bool CanvasLiquifyHandler::Apply(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.IsActive() || !w.canvas_) {
        return false;
    }
    StopDwell(w);
    std::shared_ptr<HistoryManager> history = state.hooked ? state.hooked : w.HistoryShared();
    CloseHook(w);
    if (state.session.Apply(*w.canvas_, *history)) {
        emit w.historyChanged();
    }
    w.update();
    emit w.strokeFinished();
    return true;
}

bool CanvasLiquifyHandler::Cancel(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.IsActive() || !w.canvas_) {
        return false;
    }
    StopDwell(w);
    CloseHook(w);
    Refresh(w, state.session.Cancel(*w.canvas_));
    w.update();
    emit w.strokeFinished();
    return true;
}

bool CanvasLiquifyHandler::UndoGesture(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.IsActive() || !w.canvas_) {
        return false;
    }
    StopDwell(w);
    if (state.session.GestureCount() == 0) {
        Apply(w);   // nada mais para voltar aqui dentro: o que sobrou vira um passo do documento
        return false;
    }
    RectI dirty;
    state.session.UndoGesture(*w.canvas_, dirty);
    Refresh(w, dirty);
    emit w.strokeFinished();
    return true;
}

void CanvasLiquifyHandler::RestoreAll(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.IsActive() || !w.canvas_) {
        return;
    }
    StopDwell(w);
    Refresh(w, state.session.RestoreAll(*w.canvas_));
    emit w.strokeFinished();
}

} // namespace Draw
