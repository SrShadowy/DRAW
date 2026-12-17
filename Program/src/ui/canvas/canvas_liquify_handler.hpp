#pragma once

#include "../../core/liquify/liquify_session.hpp"
#include <memory>

class QTimer;

namespace Draw {

class CanvasWidget;
struct CanvasPointerEvent;

// F22 — a ferramenta Liquify no canvas. A sessão abre no primeiro gesto e fica aberta entre
// gestos (o desenho é sempre reamostrado do original): Enter ou trocar de ferramenta aplica, Esc
// cancela, Ctrl+Z desfaz o último gesto. Aplicada, a sessão inteira é um passo de desfazer.

// Intervalo dos carimbos com o ponteiro parado e o botão apertado, em ms.
inline constexpr int kLiquifyDwellIntervalMs = 33;

struct CanvasLiquifyState {
    LiquifySession session;
    // Modo, força, dureza e pressão vêm da seção do painel; o tamanho é o do pincel do painel.
    LiquifyBrush brush;
    double pressure = 1;                    // a do último evento do gesto
    QTimer* dwell_timer = nullptr;          // filho do canvas
    std::shared_ptr<HistoryManager> hooked; // histórico com o aviso desta sessão instalado

    CanvasLiquifyState() = default;
    CanvasLiquifyState(const CanvasLiquifyState&) = delete;
    CanvasLiquifyState& operator=(const CanvasLiquifyState&) = delete;
    ~CanvasLiquifyState();
};

class CanvasLiquifyHandler {
public:
    static void SetBrush(CanvasWidget& w, const LiquifyBrush& brush);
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
    // Zera a deformação sem fechar a sessão.
    static void RestoreAll(CanvasWidget& w);

private:
    static bool Press(CanvasWidget& w, const CanvasPointerEvent& ev);
    static bool Move(CanvasWidget& w, const CanvasPointerEvent& ev);
    static bool OpenSession(CanvasWidget& w);
    static void CloseHook(CanvasWidget& w);
    static void StartDwell(CanvasWidget& w);
    static void StopDwell(CanvasWidget& w);
    static void Refresh(CanvasWidget& w, const RectI& dirty);
};

} // namespace Draw
