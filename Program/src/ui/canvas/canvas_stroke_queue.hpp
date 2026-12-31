#pragma once

#include <QObject>
#include <QPointF>
#include <QRect>
#include <QTimer>
#include <cstddef>
#include <deque>
#include <memory>
#include <optional>

class QEvent;

namespace Draw {

class CanvasWidget;

// Quanto o canvas pinta de traço antes de devolver a vez à janela (cabe num quadro de 60 Hz).
inline constexpr double kStrokeQueueBudgetMs = 12.0;
// Sem limite de tempo: pinta tudo o que falta.
inline constexpr double kStrokeNoBudget = -1.0;

// Fila do traço pesado. Quando o motor é mais lento que a caneta, os movimentos e o soltar da
// caneta que chegam do sistema deixam de ser pintados na hora: ficam guardados, na ordem, e um
// consumidor pinta por kStrokeQueueBudgetMs de cada vez, devolvendo a vez à janela entre as
// fatias. A janela segue repintando e atendendo eventos enquanto o traço alcança a caneta.
//
// O que garante o mesmo resultado de antes:
// - cada evento guardado passa depois pelo mesmo caminho de sempre (CanvasWidget::event), na
//   ordem de chegada; os tiques do estabilizador não rodam enquanto houver movimento guardado;
// - enquanto há fila, qualquer outra entrada (tecla, clique, roda, soltar em outro lugar, foco,
//   fechar, redimensionar) esvazia a fila ANTES de ser atendida, e os comandos do canvas que
//   mexem no documento também (Flush): ninguém age sobre um traço pela metade;
// - só entram na fila eventos vindos do sistema (QEvent::spontaneous): quem chama sendEvent
//   continua vendo o efeito na volta da chamada;
// - em sala do Draw Coop cada ponto vai para a rede quando é pintado, então a sala vê a mesma ordem.
//   O que chega dos outros no meio cai num traço em andamento, como sempre; só a troca do documento
//   inteiro esvazia a fila antes (CoopController::OnDocumentAboutToReload).
// Liga e desliga em Preferências (InputSettings::stroke_queue; de fábrica, ligada). Com
// DRAW_STROKE_QUEUE=0 no ambiente fica desligada seja qual for a opção (diagnóstico).
class CanvasStrokeQueue : public QObject {
public:
    // Guarda `event` (movimento ou soltar, da caneta ou do mouse) se houver fila ou se o traço
    // em andamento (`in_stroke`) estiver atrasando a tela. true = guardado: quem chamou não o
    // processa agora.
    static bool Defer(CanvasWidget& widget, QEvent* event, bool in_stroke);
    // Pintar em fatias está ligado (Preferências e DRAW_STROKE_QUEUE)?
    [[nodiscard]] static bool EnabledFor(const CanvasWidget& widget);
    // Tique do estabilizador com movimentos guardados: é descartado (true = não rodar agora). A
    // caneta andou depois dele, e são os movimentos guardados que levam o estabilizador; um tique
    // no meio deles daria um passo a mais, fora do relógio dos eventos, e mudaria o traço. É o que
    // acontecia com a janela ocupada: o temporizador não rodava enquanto houvesse evento da caneta.
    // Sem fila (o traço alcançou a caneta) o tique roda como sempre.
    [[nodiscard]] static bool SwallowTick(const CanvasWidget& widget);
    // Pinta tudo o que está guardado, agora. Sem fila, não faz nada.
    static void Flush(CanvasWidget& widget);
    // Quantos itens esperam (0 sem fila).
    [[nodiscard]] static size_t PendingCount(const CanvasWidget& widget);
    // Onde a caneta está agora (pixels do widget) enquanto há movimentos guardados. O anel do
    // cursor é desenhado ali, e não no último ponto já pintado: o traço pode atrasar, o cursor
    // não. Vazio sem fila.
    [[nodiscard]] static std::optional<QPointF> LiveCursor(const CanvasWidget& widget);
    // `event` (entregue a `target`) é outra entrada que não o traço em andamento neste canvas:
    // tecla, atalho, aperto, roda, gesto, arrastar e soltar, fechar, soltar ou arrastar com botão
    // em outro widget, e foco, tamanho ou ocultação do próprio canvas. É o que tem de esperar um
    // traço pendente (esta fila, ou a pincelada em segundo plano). Repintura, temporizadores e
    // arrumação da interface não são.
    [[nodiscard]] static bool IsOtherInput(const CanvasWidget& widget, const QObject* target,
                                           const QEvent& event);

protected:
    bool eventFilter(QObject* target, QEvent* event) override;

private:
    using Item = std::unique_ptr<QEvent>;   // um evento guardado

    explicit CanvasStrokeQueue(CanvasWidget& widget);
    [[nodiscard]] static CanvasStrokeQueue* Find(const CanvasWidget& widget);
    void Push(Item item);
    // Pinta itens por `budget_ms` (negativo = todos) e rearma o consumidor se sobrar.
    void Process(double budget_ms);
    void Run(Item& item);
    // Leva o anel do cursor para a posição do movimento que acabou de ser guardado.
    void FollowCursor(const QEvent& event);
    // A fila esvaziou: o anel volta a ser o do último ponto pintado (o mesmo lugar).
    void ReleaseCursor();

    CanvasWidget& widget_;
    std::deque<Item> items_;
    QTimer pump_;
    const QEvent* replaying_event_ = nullptr;   // evento guardado sendo entregue agora
    int running_ = 0;                           // itens em execução (mais de 1 só com laço aninhado)
    bool filtering_ = false;
    bool has_live_cursor_ = false;
    QPointF live_cursor_;
    QRect live_ring_rect_;   // onde o anel foi pedido por último, para apagá-lo ao andar
};

} // namespace Draw
