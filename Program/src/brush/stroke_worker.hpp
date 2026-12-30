#pragma once

#include "brush_engine.hpp"
#include "../core/canvas/canvas.hpp"
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace Draw {

// Intervalo entre duas entregas do que o trabalhador já pintou (~20 por segundo). Cada entrega
// copia os ladrilhos mudados; mais curto que isso, a cópia pesa no traço gigante.
inline constexpr int kStrokeProgressIntervalMs = 50;

// Traços pintados fora da thread de quem desenha, numa geração privada do documento.
//
// Quem desenha entrega, para cada traço, o começo, os pontos, os tiques do estabilizador e o fim;
// uma thread própria os aplica, NA MESMA ORDEM, a um motor de pincel só dela, sobre uma cópia do
// documento que divide os ladrilhos com o original (ShareCanvasSnapshot). Cada ladrilho em que o
// traço escreve é copiado antes (cópia na escrita), então o documento original não muda por aqui.
//
// Um traço pode começar com o anterior ainda sendo pintado: ele entra na mesma fila e é pintado
// em cima do resultado do anterior, na mesma geração privada (traços encadeados).
//
// O que volta para quem desenha, sempre como ladrilhos que a janela pode adotar sem correr risco:
//  - progresso: de kStrokeProgressIntervalMs em kStrokeProgressIntervalMs, e quando o trabalhador
//    alcança a caneta, os ladrilhos que mudaram desde a última entrega (TakeProgress), em CÓPIAS;
//  - resultado: quando o fim de um traço acaba de ser pintado, os ladrilhos que ele tocou, como
//    eram antes dele (retratos privados do motor) e como ficaram (TakeResult), na ordem dos traços.
//    O "depois" são os próprios ladrilhos da geração privada: a grade viva passa a dividi-los e
//    qualquer escrita nas duas copia antes (cópia na escrita, como em ShareTiles).
//
// Contrato de threads: tudo aqui é chamado pela thread de quem desenha; os dois avisos
// (SetCallbacks) são chamados NA THREAD DO TRABALHADOR.
class StrokeWorker {
public:
    // Ladrilhos de uma camada (chave de SparseGrid; ponteiro vazio = o ladrilho não existe).
    using TileMap = std::unordered_map<uint64_t, TilePtr>;

    struct Setup {
        int layer_id = 0;           // camada alvo (Layer::Id)
        BrushParams params;
        Color32 color{0, 0, 0, 255};
        int stabilizer_level = 0;
    };
    // Um ladrilho do progresso e o traço (número devolvido por Begin) que o pintou por último.
    struct ProgressTile {
        TilePtr tile;
        uint32_t stroke = 0;
    };
    using ProgressMap = std::unordered_map<uint64_t, ProgressTile>;
    struct Result {
        uint32_t stroke = 0;
        int layer_id = 0;
        TileMap old_tiles;       // antes do traço (os retratos do motor, para o desfazer)
        TileMap new_tiles;       // depois do traço (ladrilhos da geração privada; ver acima)
        TileMap old_wet_tiles;
        TileMap new_wet_tiles;
        uint32_t wet_clock = 0;  // relógio de secagem depois do traço
    };

    StrokeWorker();
    ~StrokeWorker();
    StrokeWorker(const StrokeWorker&) = delete;
    StrokeWorker& operator=(const StrokeWorker&) = delete;

    // Para a thread; o que estava na fila não chega a ser pintado. Idempotente; o destrutor chama.
    // Quem desenha chama antes de sumir com o objeto para não sobrar aviso a caminho de um dono
    // morto.
    void Stop();

    // `on_progress`: há ladrilhos novos para TakeProgress (um aviso por recolhida). `on_finished`:
    // há um resultado novo para TakeResult. Chamar uma vez, antes do primeiro Begin.
    void SetCallbacks(std::function<void()> on_progress, std::function<void()> on_finished);

    // Começa um traço e devolve o número dele. Sem traço pendente, a geração privada é tirada de
    // `document`; com traço pendente, o novo entra na fila e é pintado em cima do anterior.
    uint32_t Begin(const Canvas& document, Setup setup, const StrokePoint& first);
    void AddPoint(const StrokePoint& point);
    // Tique do estabilizador (o temporizador de quem desenha). Descartado se ainda há pontos por
    // pintar: a caneta já andou depois dele. Vale como no traço pintado na hora: só anda enquanto
    // o estabilizador tem distância a alcançar, e um ponto novo o rearma.
    void Tick();
    void End();
    // Espera todos os traços já encerrados com End acabarem de ser pintados.
    void WaitAllFinished();
    // O mesmo, por no máximo `ms`. false = ainda falta.
    [[nodiscard]] bool WaitAllFinishedFor(int ms);

    // Há traço começado cujo resultado ainda não foi recolhido.
    [[nodiscard]] bool HasPending() const noexcept { return pending_strokes_ > 0; }
    [[nodiscard]] bool StrokeOpen() const noexcept { return stroke_open_; }
    // Camada dos traços pendentes (a do último Begin).
    [[nodiscard]] int LayerId() const noexcept { return layer_id_; }
    // Tempo de motor já gasto pintando o traço `stroke` (0 se o trabalhador está em outro traço).
    // É o que decide se a silhueta vale a pena: traço curto não chega a este tempo.
    [[nodiscard]] double PaintElapsedMs(uint32_t stroke) const;

    [[nodiscard]] ProgressMap TakeProgress();
    // Descarta o progresso ainda não recolhido e libera o aviso (fim da pincelada, ou recolha que
    // chegou atrasada). Sem isto, um lote pendente deixaria o aviso preso para o traço seguinte.
    void DiscardProgress();
    // O próximo resultado, na ordem dos traços; vazio se o próximo ainda não terminou.
    [[nodiscard]] std::optional<Result> TakeResult();

private:
    enum class OpKind : uint8_t { Begin, Point, Tick, End };
    struct Op {
        OpKind kind = OpKind::Point;
        StrokePoint point;
        std::shared_ptr<const Setup> setup;   // só no Begin
        uint32_t stroke = 0;                  // só no Begin
    };

    void Push(Op op);
    void Run();
    void Apply(const Op& op);
    // Na thread do trabalhador: anota o que o último carimbo sujou e entrega se já passou o intervalo.
    void NoteStamp();
    void Deliver();
    [[nodiscard]] Result CollectResult();

    // Só de quem desenha.
    int pending_strokes_ = 0;
    bool stroke_open_ = false;
    int layer_id_ = 0;
    uint32_t next_stroke_ = 1;

    // Geração privada: trocada por quem desenha só sem traço pendente (o trabalhador está parado).
    CanvasPtr work_;

    // Só do trabalhador.
    BrushEngine engine_;
    uint32_t painting_stroke_ = 0;
    int painting_layer_id_ = 0;
    bool tick_armed_ = false;   // o "temporizador ligado" do traço pintado na hora
    std::unordered_set<uint64_t> dirty_;   // ladrilhos mudados desde a última entrega
    std::chrono::steady_clock::time_point last_delivery_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::condition_variable done_;
    std::deque<Op> ops_;                  // sob mutex_
    std::function<void()> on_progress_;   // sob mutex_
    std::function<void()> on_finished_;   // sob mutex_
    ProgressMap progress_;                // sob mutex_: entregue e ainda não recolhido
    bool progress_announced_ = false;     // sob mutex_: já há um aviso a caminho
    uint32_t paint_stroke_ = 0;           // sob mutex_: traço cujo tempo está em paint_ms_
    double paint_ms_ = 0.0;               // sob mutex_: soma do tempo de motor do traço
    std::deque<Result> results_;          // sob mutex_
    int unfinished_ = 0;                  // sob mutex_: traços começados cujo fim ainda não foi pintado
    bool quit_ = false;                   // sob mutex_
    std::thread thread_;
};

} // namespace Draw
