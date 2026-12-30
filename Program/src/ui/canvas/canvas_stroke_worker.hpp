#pragma once

#include "../../brush/stroke_worker.hpp"
#include "../../core/history/history_manager.hpp"
#include "../tool_panels/tool_palette.hpp"
#include <QObject>
#include <QPoint>
#include <QTimer>
#include <cstdint>
#include <deque>
#include <unordered_set>
#include <vector>

class QEvent;

namespace Draw {

class CanvasWidget;

// A silhueta do gesto no overlay de traços: um autor que a sala nunca usa.
inline constexpr uint16_t kLocalStrokePreviewAuthor = 0xFFFF;

// Prova de conceito: pincelada pesada em segundo plano (brainstorm_otimization.md, ideia 5).
// Desligada de fábrica; liga em Preferências → Desempenho (InputSettings::stroke_worker) ou
// com DRAW_STROKE_WORKER=1 no ambiente.
//
// Com ela, um traço de pincel de pigmento não é pintado dentro dos eventos da caneta: os pontos vão
// para um StrokeWorker, que os pinta numa geração privada do documento. Na tela:
//  - a tinta exata chega em lotes e é revelada aos poucos, alguns ladrilhos por vez;
//  - se o cálculo passar de um limite de tempo de motor, uma silhueta cinza do gesto aparece
//    (a prévia dos traços remotos da sala) para mostrar o que a tinta ainda não alcançou; um
//    traço curto não chega a piscá-la;
//  - quando o traço termina, os ladrilhos finais entram no documento, UM passo de desfazer é
//    registrado e a silhueta dele some.
// Um traço novo pode começar com o anterior ainda sendo calculado: entra na mesma fila.
//
// A pincelada pertence ao DOCUMENTO em que começou: trocar de aba não a interrompe, e o resultado
// entra nesse documento (e no histórico dele) mesmo que a janela esteja mostrando outro.
//
// O que espera a pincelada terminar (ela é encerrada, calculada e publicada antes):
//  - tudo o que vai ALTERAR o documento dela: toda transação (DocumentTransaction avisa antes de
//    mexer), desfazer e refazer, clique na folha que vá para outra ferramenta, a reta do Shift;
//  - salvar, exportar e fechar o documento; os botões do painel de camadas; item de menu e atalho que
//    não estejam na lista de baixo; soltar algo arrastado; botão lateral da caneta.
//    Se a espera durar, o aviso "Aplicando pincelada…" aparece antes de a janela parar.
// O que NÃO espera: roda e zoom, mover a vista, trocar de aba, clicar nos outros painéis, abrir um menu,
// escolher outra camada, os atalhos e itens de menu de ferramenta, pincel, cor e vista
// (LeavesDocumentAlone, em shortcut_actions.hpp), escrever num campo de texto, outro traço de pigmento
// na mesma camada. O salvamento automático só roda com o canvas parado
// (CanvasStrokeHandler::StrokeBusy).
//
// Fora da prova (seguem o caminho de sempre): sala do Draw Coop, simetria, máscara, régua e
// perspectiva, gravação de sessão e os outros pincéis.
//
// Este objeto é filho do canvas e guarda o trabalhador e o que está a caminho da tela; a lógica
// que mexe no canvas fica em CanvasStrokeHandler (canvas_stroke_worker.cpp).
class CanvasStrokeJob : public QObject {
public:
    [[nodiscard]] static CanvasStrokeJob* Find(const CanvasWidget& widget);
    [[nodiscard]] static CanvasStrokeJob& Of(CanvasWidget& widget);
    // Todos os que existem (um por canvas que já usou a pincelada em segundo plano).
    [[nodiscard]] static std::vector<CanvasStrokeJob*>& All();

    // Liga ou desliga a vigia das outras entradas (filtro na aplicação) enquanto há pincelada.
    void Watch(bool on);
    // Espera o cálculo acabar; se demorar, mostra o aviso antes.
    void WaitShowingNotice();
    [[nodiscard]] CanvasWidget& Widget() noexcept { return widget_; }
    // Põe o ladrilho na fila de revelação (uma vez só enquanto espera).
    void QueueReveal(uint64_t key);
    // Quanto um evento tem de esperar a pincelada pendente. CloseStroke: não espera o cálculo, só encerra
    // o traço que estiver aberto (a caneta ainda na mesa).
    enum class Wait : uint8_t { No, CloseStroke, IfShownDocument, Always };

    struct StrokeInfo {
        uint32_t stroke = 0;           // número do traço no trabalhador (e id da silhueta dele)
        ToolId tool = ToolId::Pen;     // ferramenta com que foi feito (nome do passo de desfazer)
        double size_px = 1.0;          // tamanho do pincel no começo (espaçamento e largura da prévia)
        bool preview_active = false;   // a silhueta já entrou no overlay?
        // Pontos amostrados da prévia enquanto ela ainda não está na tela. Guardá-los permite
        // desenhá-la inteira quando o cálculo passa do limite, sem começar no meio do gesto.
        std::vector<StrokePoint> preview_points;
    };

    // A pincelada pendente é do documento que o canvas está mostrando agora?
    [[nodiscard]] bool ConcernsShownDocument() const;

    StrokeWorker worker;
    CanvasPtr document;                      // documento dos traços pendentes (vazio sem pendência)
    std::shared_ptr<HistoryManager> history; // e o histórico dele
    std::deque<StrokeInfo> strokes;          // traços pendentes, na ordem em que começaram
    uint32_t published_through = 0;          // último traço já publicado
    // Progresso já posto no documento, de traços ainda não publicados (volta por cima do
    // resultado de um traço anterior quando ele é publicado).
    StrokeWorker::ProgressMap shown;
    std::deque<uint64_t> reveal;             // ladrilhos esperando recomposição na tela
    std::unordered_set<uint64_t> reveal_waiting;
    const Canvas* reveal_for = nullptr;      // documento dos ladrilhos na fila de revelação
    Vec2 last_point{0, 0};                   // último ponto que entrou na silhueta
    StrokePoint last_seen;                   // último ponto do traço aberto (a silhueta vai até ele no fim)
    QPoint last_cursor;
    bool publishing = false;
    QTimer notice_timer;                     // "Aplicando pincelada…" só aparece se a espera durar
    QTimer reveal_timer;

protected:
    bool eventFilter(QObject* target, QEvent* event) override;

private:
    explicit CanvasStrokeJob(CanvasWidget& widget);
    ~CanvasStrokeJob() override;
    [[nodiscard]] Wait WaitFor(const QObject* target, const QEvent& event) const;

    CanvasWidget& widget_;
    bool watching_ = false;
};

} // namespace Draw
