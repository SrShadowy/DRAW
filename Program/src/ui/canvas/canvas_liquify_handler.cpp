#include "canvas_liquify_handler.hpp"
#include "canvas_pointer_handler.hpp"
#include "canvas_render_handler.hpp"
#include "canvas_selection_handler.hpp"
#include "canvas_widget.hpp"
#include "../../core/layers/layer_tree.hpp"
#include "../../net/coop_plane.hpp"
#include <QTimer>
#include <algorithm>

namespace Draw {

namespace {

// A pressão que vira força: a da caneta passa pela curva das Preferências; o mouse vale 1.
[[nodiscard]] double GesturePressure(const CanvasWidget& w, const CanvasPointerEvent& ev) noexcept {
    return ev.is_tablet ? ApplyPressureCurve(w.GetInputSettings().pressure_curve, ev.pressure) : 1;
}

// As camadas do gesto, pela escolha do painel.
// Visíveis: todas as raster à mostra e desbloqueadas, seja qual for a ativa.
// Selecionada/grupo (F22c): as mesmas de mover e transformar (F39a): a ativa, as marcadas no
// painel e, onde uma delas é pasta, tudo o que está dentro. Só raster desbloqueada; Linework fica
// de fora e camada oculta dentro do grupo deforma junto, para voltar alinhada. Sem pasta nem
// seleção múltipla, é a camada ativa, se aceita liquify e está à mostra.
[[nodiscard]] std::vector<int> TargetLayerIds(const CanvasWidget& w, const Canvas& canvas, LiquifyTargets scope) {
    if (scope == LiquifyTargets::Visible) {
        return CollectVisibleRasterTargets(canvas);
    }
    std::vector<int> group = CanvasSelectionHandler::GestureTargets(w);
    group.erase(std::remove_if(group.begin(), group.end(),
                               [&canvas](int id) { return !LiquifySession::Accepts(canvas.FindLayerById(id)); }),
                group.end());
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

void CanvasLiquifyHandler::SetTargets(CanvasWidget& w, LiquifyTargets targets) {
    w.liquify_.targets = targets;
}

LiquifyTargets CanvasLiquifyHandler::Targets(const CanvasWidget& w) {
    return w.liquify_.targets;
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

// Na sala do Draw Coop: todas as camadas do gesto têm de poder ser editadas por mim. false = já
// avisou; o gesto não começa.
bool CanvasLiquifyHandler::RoomAllows(CanvasWidget& w, const std::vector<int>& targets) {
    if (!w.CoopInSession()) {
        return true;
    }
    for (const int id : targets) {
        if (w.coop_hooks_.allow_stroke && !w.coop_hooks_.allow_stroke(id)) {
            return false;   // allow_stroke já avisou de quem é a camada
        }
    }
    return true;
}

// Manda para a sala o que a sessão aplicada mudou: um delta por camada (e um da máscara dela), todos
// no mesmo gesto (um Ctrl+Z na sala desfaz a sessão inteira).
void CanvasLiquifyHandler::SubmitToRoom(const CanvasWidget& w, const std::vector<LiquifyLayerChange>& changes) {
    bool sent = false;
    for (const LiquifyLayerChange& change : changes) {
        sent = w.CoopSubmitTiles(change.layer_id, change.old_tiles, sent) || sent;
        sent = w.CoopSubmitTiles(Coop::MaskPlaneOf(change.layer_id), change.old_mask_tiles, sent) || sent;
    }
}

bool CanvasLiquifyHandler::OpenSession(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    const std::vector<int> targets = TargetLayerIds(w, *w.canvas_, state.targets);
    if (state.session.IsActive() && state.session.LayerIds() != targets) {
        Apply(w);   // as camadas mudaram: a sessão anterior vira o passo dela
    }
    if (state.session.IsActive()) {
        return true;
    }
    if (targets.empty() || !RoomAllows(w, targets)) {
        return false;
    }
    // Na sala a umidade é do anfitrião (vem com os ladrilhos dele): não deforma aqui.
    state.in_room = w.CoopInSession();
    if (!state.session.Begin(*w.canvas_, targets, /*with_wet=*/!state.in_room)) {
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
        std::vector<LiquifyLayerChange> changes;
        widget->liquify_.session.ApplyDetached(*history, &changes);
        SubmitToRoom(*widget, changes);
        NotifyAdjust(*widget);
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
    StartTimer(w);
}

void CanvasLiquifyHandler::StartTimer(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.dwell_timer) {
        state.dwell_timer = new QTimer(&w);
        CanvasWidget* widget = &w;
        QObject::connect(state.dwell_timer, &QTimer::timeout, widget, [widget]() { Tick(*widget); });
    }
    state.dwell_timer->start(kLiquifyDwellIntervalMs);
}

void CanvasLiquifyHandler::Tick(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.InGesture() || !w.canvas_) {
        StopDwell(w);
        return;
    }
    if (!state.session.IsCoasting()) {
        Refresh(w, state.session.Dwell(*w.canvas_, state.brush, state.pressure));
        return;
    }
    Refresh(w, state.session.CoastStep(*w.canvas_));
    if (!state.session.IsCoasting()) {
        EndGesture(w);   // o embalo acabou: agora o gesto termina de verdade
    }
}

void CanvasLiquifyHandler::NotifyAdjust(CanvasWidget& w) {
    const LiquifySession& session = w.liquify_.session;
    emit w.liquifyAdjustChanged(session.CanAdjust() && !w.liquify_.in_room, session.AdjustAmount());
}

void CanvasLiquifyHandler::Adjust(CanvasWidget& w, double amount) {
    CanvasLiquifyState& state = w.liquify_;
    if (!w.canvas_ || state.in_room || !state.session.CanAdjust()) {
        return;
    }
    Refresh(w, state.session.Adjust(*w.canvas_, amount));
    NotifyAdjust(w);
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
    CanvasRenderHandler::MarkRectDirty(w, dirty);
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
    EndGesture(w);   // a inércia do gesto anterior para onde está
    if (!OpenSession(w)) {
        return true;
    }
    CanvasLiquifyState& state = w.liquify_;
    state.brush.size_px = w.brush_engine_.Params().size;
    state.pressure = GesturePressure(w, ev);
    Refresh(w, state.session.Press(*w.canvas_, state.brush, ev.canvas_pos, state.pressure));
    state.motion.clear();
    TrackMotion(state, ev);
    NotifyAdjust(w);
    StartDwell(w);
    return true;
}

bool CanvasLiquifyHandler::Move(CanvasWidget& w, const CanvasPointerEvent& ev) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.InGesture() || state.session.IsCoasting() || !w.canvas_) {
        return false;   // só passando o ponteiro: o anel do cursor segue pelo caminho de sempre
    }
    state.pressure = GesturePressure(w, ev);
    TrackMotion(state, ev);
    Refresh(w, state.session.Move(*w.canvas_, state.brush, ev.canvas_pos, state.pressure));
    return true;
}

void CanvasLiquifyHandler::EndGesture(CanvasWidget& w) {
    StopDwell(w);
    if (!w.liquify_.session.InGesture()) {
        return;
    }
    w.liquify_.session.Release();
    w.update();   // durante o gesto a tela saiu aos pedaços: agora a vista inteira volta ao cache
    if (w.liquify_.in_room) {
        Apply(w);   // F22d: na sala o gesto vale ao soltar (Apply já avisa o fim do traço)
        return;
    }
    NotifyAdjust(w);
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
            if (w.liquify_.session.IsCoasting()) {
                return true;   // outro botão solto no meio da inércia: ela segue de onde está
            }
            if (!StartMomentum(w, ev)) {
                EndGesture(w);
            }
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
    if (state.in_room && !w.CoopInSession()) {
        return Cancel(w);   // a sala saiu do alcance: sem enviar, a prévia não pode ficar no documento
    }
    StopDwell(w);
    std::shared_ptr<HistoryManager> history = state.hooked ? state.hooked : w.HistoryShared();
    CloseHook(w);
    std::vector<LiquifyLayerChange> changes;
    if (state.session.Apply(*w.canvas_, *history, &changes)) {
        emit w.historyChanged();
    }
    SubmitToRoom(w, changes);
    NotifyAdjust(w);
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
    NotifyAdjust(w);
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
    NotifyAdjust(w);
    emit w.strokeFinished();
    return true;
}

void CanvasLiquifyHandler::RoomChangedTiles(CanvasWidget& w, int layer_id,
                                            const std::vector<std::pair<int32_t, int32_t>>& tiles,
                                            bool authority) {
    layer_id = Coop::LayerOfPlane(layer_id);   // a prévia mexe nos pixels e na máscara da camada
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.IsActive() || !w.canvas_) {
        return;
    }
    if (!authority) {
        Refresh(w, state.session.Rebase(*w.canvas_, layer_id, tiles));
        return;
    }
    const std::vector<int> ids = state.session.LayerIds();
    if (std::find(ids.begin(), ids.end(), layer_id) != ids.end()) {
        Apply(w);
    }
}

void CanvasLiquifyHandler::RestoreAll(CanvasWidget& w) {
    CanvasLiquifyState& state = w.liquify_;
    if (!state.session.IsActive() || !w.canvas_) {
        return;
    }
    StopDwell(w);
    Refresh(w, state.session.RestoreAll(*w.canvas_));
    NotifyAdjust(w);
    emit w.strokeFinished();
}

} // namespace Draw
