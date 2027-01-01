#pragma once

#include "../../brush/stroke_worker.hpp"
#include "../../core/base/types.hpp"
#include "../../core/tiles/tile.hpp"
#include <QRect>
#include <QPoint>
#include <cstdint>
#include <functional>
#include <span>
#include <unordered_map>

class QPainter;

namespace Draw {

class BrushEngine;
class Canvas;
class CanvasStrokeJob;
class CanvasWidget;
struct StrokePoint;
class DocumentTransaction;
class GpuDabAccelerator;

// Manipulador modular de execução e transação de traços (Clean Architecture/Gate G5)
class CanvasStrokeHandler {
public:
    static void ProcessStrokeInput(CanvasWidget& widget, Vec2 screen_pos,
                                   double pressure, double tilt, double azimuth,
                                   double timestamp = 0.0);
    static void DrawStraightLine(CanvasWidget& widget, Vec2 p0, Vec2 p1);
    // Pinta algo por baixo do traço, no mesmo passo de desfazer, e devolve os ladrilhos de antes.
    using PathUnderlay = std::function<std::unordered_map<uint64_t, TilePtr>()>;
    // Um traço inteiro do pincel ativo por `path` (pressão cheia, sem estabilizador), com simetria e
    // sala, como um passo de desfazer chamado `name`. Com `underlay` a sala recebe o resultado pronto
    // (ladrilhos) em vez dos pontos; com `path` vazio, só ele é pintado.
    static void DrawPath(CanvasWidget& widget, std::span<const Vec2> path, const char* name,
                         const PathUnderlay& underlay = {});
    // Shift-Linha (reta do último ponto até o clique) só vale para ferramenta de pincel, sem
    // transformação, mover ou pan em curso. Decide a guia desenhada e o clique.
    [[nodiscard]] static bool StraightLineShiftAvailable(const CanvasWidget& widget);
    // Retângulo de tela da linha-guia da reta (vazio quando ela não aparece).
    [[nodiscard]] static QRect StraightGuideScreenRect(const CanvasWidget& w);
    static void BeginStrokeTransaction(CanvasWidget& widget);
    static void CommitStrokeTransaction(CanvasWidget& widget);
    // F64, camada residente: o acelerador do traço em andamento, se ele está mantendo a camada
    // riscada na placa (nullptr fora disso). Com ele, os ladrilhos dessa camada estão atrasados
    // até o fim do traço e a região riscada é pintada por PaintResidentStroke.
    [[nodiscard]] static GpuDabAccelerator* ResidentAccelerator(const CanvasWidget& widget);
    static void PaintResidentStroke(CanvasWidget& widget, QPainter& painter, const QRect& screen_rect);
    // Entrega a `tx` os retratos dos ladrilhos que `engine` tocou: os da máscara quando o traço
    // pinta nela (F25), senão os de cor e de umidade.
    static void AdoptStrokeOldTiles(DocumentTransaction& tx, const BrushEngine& engine, int layer_id);
    // O traço que vai começar pinta na máscara da camada ativa? Ajusta o motor. false = a sala do
    // Draw Coop não deixa (a máscara não trafega) e o traço não deve começar.
    static bool PrepareStrokeTarget(CanvasWidget& widget);

    static QRect CalculateCursorScreenRect(const CanvasWidget& widget, QPoint screen_pt);
    static QRect MapCanvasRectToScreen(const CanvasWidget& widget, const RectI& canvas_rect);
    static void UpdateCursorAt(CanvasWidget& widget, QPoint screen_pt);

    // Mais um ponto do traço aberto, para todos que o acompanham: motor, gravação, cópias da
    // simetria, forma automática e sala (canvas_stroke_extend.cpp).
    static void ExtendStroke(CanvasWidget& widget, const StrokePoint& point);
    // F41d, elipse e curva: antes de o traço chegar a `to`, entrega os pontos do caminho da guia por
    // onde ele passou, para não cortar a curva em linha reta. Sem essas guias não faz nada.
    static void ExtendAlongGuide(CanvasWidget& widget, const StrokePoint& to);
    // O traço em andamento pode virar forma automática: sem cópias da simetria e fora da elipse e da
    // curva da guia, que já dão a forma.
    [[nodiscard]] static bool RecordsAutoShape(const CanvasWidget& widget);

    // Traço pesado (canvas_stroke_present.cpp). Fim do traço no motor principal, com a tela
    // acompanhando os carimbos que o fim ainda solta.
    static void EndEngineStroke(CanvasWidget& widget);
    // Só os carimbos que o fim ainda solta, com o traço aberto (CanvasStrokeLanding).
    static void FinishEnginePath(CanvasWidget& widget);
    // A caneta está no meio de um traço no motor do canvas: aberto e ainda não solto.
    [[nodiscard]] static bool PenInStroke(const CanvasWidget& widget);
    // Se o que `engine` já pintou espera há mais de kStrokePresentIntervalMs, repinta agora.
    static void PresentStampedIfOverdue(CanvasWidget& widget, const BrushEngine& engine);
    // Onde o anel do cursor é desenhado agora, em pixels de tela.
    [[nodiscard]] static QRect CursorRingScreenRectNow(const CanvasWidget& widget);

    // Há um traço aberto: no motor do canvas, ou numa pincelada em segundo plano.
    [[nodiscard]] static bool StrokeOpen(const CanvasWidget& widget);
    // Termina o que estiver pendente antes de outra coisa agir no documento que está na tela:
    // pinta a fila do traço pesado e, se há pincelada em segundo plano NESSE documento, encerra,
    // espera e publica.
    static void SettlePendingStroke(CanvasWidget& widget);
    // O mesmo, seja qual for o documento da pincelada (salvar, exportar, fechar, sair).
    static void SettleAllStrokes(CanvasWidget& widget);
    // Sai do traço sem esperar o cálculo: pinta a fila e, se a caneta ainda está na mesa numa
    // pincelada em segundo plano, encerra o traço ali (trocar de aba ou de ferramenta).
    static void ReleaseOpenStroke(CanvasWidget& widget);
    // Aviso do núcleo: uma transação vai alterar `canvas`. A pincelada pendente nele termina antes.
    static void SettleStrokesOn(Canvas& canvas);

    // O canvas não está parado: há traço aberto, pincelada em segundo plano ou fila do traço pesado.
    // O salvamento automático espera isso passar.
    [[nodiscard]] static bool StrokeBusy(const CanvasWidget& widget);

    // Pincelada em segundo plano (canvas_stroke_worker.{hpp,cpp}; prova de conceito, desligada de
    // fábrica). Try/Add/Tick/End devolvem true quando a pincelada em segundo plano cuidou do
    // passo; false = segue o caminho de sempre.
    static bool TryBeginWorkerStroke(CanvasWidget& widget, const StrokePoint& first, QPoint cursor_pt);
    static bool AddWorkerPoint(CanvasWidget& widget, const StrokePoint& point, QPoint cursor_pt);
    static bool TickWorkerStroke(CanvasWidget& widget);
    static bool EndWorkerStroke(CanvasWidget& widget, Vec2 c_pos);
    // O aperto que está chegando ao canvas (com `mods`) vai virar outro traço de pigmento na
    // mesma camada: entra na fila do trabalhador em vez de esperar a pincelada pendente.
    [[nodiscard]] static bool ChainsWorkerStroke(const CanvasWidget& widget, Qt::KeyboardModifiers mods);
    // Mostra o que o trabalhador já pintou: leva para o documento os ladrilhos entregues até aqui.
    static void ShowWorkerProgress(CanvasWidget& widget);
    // Recompõe na tela os próximos ladrilhos da fila de revelação (`all`: todos de uma vez).
    static void RevealWorkerTiles(CanvasWidget& widget, bool all);
    // Publica os traços que o trabalhador já terminou, na ordem: ladrilhos finais no documento e
    // um passo de desfazer por traço.
    static void PublishWorkerStroke(CanvasWidget& widget);
    // Há pincelada em segundo plano em andamento ou esperando publicação.
    [[nodiscard]] static bool WorkerStrokePending(const CanvasWidget& widget);

private:
    // Os pontos de DrawPath no motor. `live_in_room`: manda cada um para a sala.
    static void StampPath(CanvasWidget& widget, std::span<const Vec2> path, int layer_id, bool live_in_room);
    [[nodiscard]] static bool WorkerStrokeAllowed(const CanvasWidget& widget);
    static void AddWorkerPreview(CanvasWidget& widget, CanvasStrokeJob& job, const StrokePoint& point,
                                 QPoint cursor_pt, bool force);
    // Entra com a silhueta no overlay, desenhando os pontos já amostrados. Só depois que o motor
    // gastou tempo bastante para o gesto não caber num traço curto.
    static void ActivateWorkerPreview(CanvasWidget& widget, CanvasStrokeJob& job);
    static void MaybeActivateWorkerPreview(CanvasWidget& widget, CanvasStrokeJob& job);
    static void ApplyWorkerResult(CanvasWidget& widget, CanvasStrokeJob& job, const StrokeWorker::Result& result);
    static void SettleWorkerJob(CanvasWidget& widget, CanvasStrokeJob& job);
};

} // namespace Draw
