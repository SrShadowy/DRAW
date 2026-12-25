#pragma once

#include "../../core/liquify/liquify_session.hpp"
#include "../../core/liquify/liquify_targets.hpp"
#include <memory>
#include <utility>
#include <vector>

class QTimer;

namespace Draw {

class CanvasWidget;
struct CanvasPointerEvent;

// F22 — a ferramenta Liquify no canvas. A sessão abre no primeiro gesto e fica aberta entre
// gestos (o desenho é sempre reamostrado do original): Enter ou trocar de ferramenta aplica, Esc
// cancela, Ctrl+Z desfaz o último gesto. Aplicada, a sessão inteira é um passo de desfazer.
// F22d — na sala do Draw Coop cada gesto é aplicado ao soltar e vai para a sala como um gesto só
// (o mesmo caminho do balde e do mover): a prévia fica no documento, que na sala é conferido entre
// os participantes, então não pode ficar aberta entre gestos.

// Intervalo dos carimbos com o ponteiro parado e o botão apertado, em ms.
inline constexpr int kLiquifyDwellIntervalMs = 33;
// Trecho final do gesto que diz a velocidade da caneta ao sair (inércia), em ms.
inline constexpr double kLiquifyVelocityWindowMs = 80;

struct LiquifyMotionSample {
    double timestamp = 0;   // ms
    Vec2 pos;
    double pressure = 1;
};

struct CanvasLiquifyState {
    LiquifySession session;
    // Modo, força, dureza e pressão vêm da seção do painel; o tamanho é o do pincel do painel.
    LiquifyBrush brush;
    LiquifyTargets targets = LiquifyTargets::Selected;   // quais camadas o gesto alcança
    double pressure = 1;                    // a do último evento do gesto
    bool in_room = false;                   // a sessão abriu numa sala do Draw Coop
    QTimer* dwell_timer = nullptr;          // filho do canvas; carimba parado e na inércia
    std::vector<LiquifyMotionSample> motion; // o trecho final do gesto (inércia)
    std::shared_ptr<HistoryManager> hooked; // histórico com o aviso desta sessão instalado

    CanvasLiquifyState() = default;
    CanvasLiquifyState(const CanvasLiquifyState&) = delete;
    CanvasLiquifyState& operator=(const CanvasLiquifyState&) = delete;
    ~CanvasLiquifyState();
};

class CanvasLiquifyHandler {
public:
    static void SetBrush(CanvasWidget& w, const LiquifyBrush& brush);
    // Quais camadas o gesto alcança. Vale a partir do próximo gesto (que aplica a sessão aberta,
    // se as camadas mudarem).
    static void SetTargets(CanvasWidget& w, LiquifyTargets targets);
    [[nodiscard]] static LiquifyTargets Targets(const CanvasWidget& w);
    [[nodiscard]] static const LiquifyBrush& Brush(const CanvasWidget& w);
    [[nodiscard]] static bool IsSessionOpen(const CanvasWidget& w);
    [[nodiscard]] static const LiquifySession& Session(const CanvasWidget& w);

    // Ponteiro com a ferramenta Liquify ativa. true = o evento foi tratado aqui.
    static bool HandlePointer(CanvasWidget& w, const CanvasPointerEvent& ev);
    // Enter aplica e Esc cancela a sessão aberta. true = a tecla foi usada.
    static bool HandleKey(CanvasWidget& w, int key);
    // Solta o gesto em andamento (foco perdido no meio do arrasto).
    static void EndGesture(CanvasWidget& w);

    // Grava a sessão como um passo de desfazer. false = não havia sessão.
    static bool Apply(CanvasWidget& w);
    // Devolve o original. false = não havia sessão.
    static bool Cancel(CanvasWidget& w);
    // Ctrl+Z com a sessão aberta: desfaz o último gesto. Sem gesto para desfazer, grava a sessão
    // e devolve false (o desfazer do documento segue).
    static bool UndoGesture(CanvasWidget& w);
    // Intensidade (0 a 1) de tudo o que a sessão já deformou. O canvas avisa o painel por
    // CanvasWidget::liquifyAdjustChanged.
    static void Adjust(CanvasWidget& w, double amount);
    // Zera a deformação sem fechar a sessão.
    static void RestoreAll(CanvasWidget& w);
    // F22d: a sala escreveu em ladrilhos de uma camada (`layer_id` negativo = não se sabe qual) no
    // meio de um gesto. No convidado a prévia é refeita por cima do que chegou. No anfitrião
    // (`authority`) o documento é o da sala e a edição do outro já foi feita sobre a prévia: o
    // gesto é aplicado ali mesmo.
    static void RoomChangedTiles(CanvasWidget& w, int layer_id,
                                 const std::vector<std::pair<int32_t, int32_t>>& tiles, bool authority);

private:
    static bool Press(CanvasWidget& w, const CanvasPointerEvent& ev);
    static bool Move(CanvasWidget& w, const CanvasPointerEvent& ev);
    static bool OpenSession(CanvasWidget& w);
    [[nodiscard]] static bool RoomAllows(CanvasWidget& w, const std::vector<int>& targets);
    static void SubmitToRoom(const CanvasWidget& w, const std::vector<LiquifyLayerChange>& changes);
    static void CloseHook(CanvasWidget& w);
    static void StartDwell(CanvasWidget& w);
    static void StopDwell(CanvasWidget& w);
    static void StartTimer(CanvasWidget& w);
    static void Tick(CanvasWidget& w);
    static void NotifyAdjust(CanvasWidget& w);
    // Inércia (canvas_liquify_momentum.cpp). StartMomentum: true = o gesto segue sozinho.
    static void TrackMotion(CanvasLiquifyState& state, const CanvasPointerEvent& ev);
    static void DropOldMotion(CanvasLiquifyState& state, double now);
    static bool StartMomentum(CanvasWidget& w, const CanvasPointerEvent& ev);
    static void Refresh(CanvasWidget& w, const RectI& dirty);
};

} // namespace Draw
