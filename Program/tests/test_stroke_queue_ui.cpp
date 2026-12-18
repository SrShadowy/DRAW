// Fila do traço pesado: com o motor mais lento que a caneta, os movimentos vindos do sistema
// ficam guardados e são pintados em fatias, com a janela atendendo o laço de eventos no meio.
// O documento, o desfazer e a ordem dos efeitos têm de ser os de um traço pintado na hora.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_brush_drag_handler.hpp"
#include "../src/ui/canvas/canvas_stroke_queue.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include "heavy_stroke_scene.hpp"
#include "stroke_queue_fixture.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;
using namespace DrawTest::HeavyStroke;
using namespace DrawTest::StrokeQueue;

namespace {

// Teste 1: pincel gigante. Os eventos voltam na hora (ficam guardados), a janela atende o laço de
// eventos enquanto o traço alcança a caneta, e o resultado é o de um traço pintado na hora.
void TestGiantStrokeIsQueued() {
    constexpr int kEvents = 8;
    constexpr int kLoopProbeMs = 10;
    constexpr int kMinLoopTurns = 5;
    constexpr int kMinPaints = 4;
    constexpr double kMaxSendShare = 0.5;   // entregar os eventos custa menos que metade do traço
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    const uint64_t before = TestHash::HashCanvasPixels(*canvas);
    StrokeView view(canvas, params);
    const size_t steps_before = view.widget.History().UndoSteps();

    int loop_turns = 0;   // quantas vezes a janela atendeu um temporizador qualquer durante o traço
    QTimer probe;
    probe.callOnTimeout([&loop_turns]() { ++loop_turns; });
    probe.start(kLoopProbeMs);

    view.widget.paints.clear();
    const Clock::time_point begin = Clock::now();
    const EnginePoints points = SendStroke(view, kEvents, 1, true);
    const double send_ms = MsBetween(begin, Clock::now());
    const size_t queued = CanvasStrokeQueue::PendingCount(view.widget);
    assert(queued > 0);                      // o traço não foi pintado inteiro dentro dos eventos
    assert(view.engine.IsInStroke());        // nem terminou: o soltar está na fila
    loop_turns = 0;

    const bool done = WaitUntil([&view]() { return StrokeDone(view); });
    assert(done);
    (void)done;
    const double total_ms = MsBetween(begin, Clock::now());
    probe.stop();

    double longest_frozen_ms = 0;
    Clock::time_point last = begin;
    for (const Clock::time_point& paint : view.widget.paints) {
        longest_frozen_ms = std::max(longest_frozen_ms, MsBetween(last, paint));
        last = paint;
    }
    std::cout << "  Óleo Real 5000 px, 8 eventos: entregues em " << send_ms << " ms (" << queued
              << " na fila), traço pronto em " << total_ms << " ms, " << view.widget.paints.size()
              << " repinturas, maior intervalo sem repintura " << longest_frozen_ms << " ms, laço de eventos atendido "
              << loop_turns << " vezes no meio" << std::endl;
    assert(send_ms <= total_ms * kMaxSendShare);
    assert(loop_turns >= kMinLoopTurns);
    assert(static_cast<int>(view.widget.paints.size()) >= kMinPaints);

    assert(view.widget.order == StrokeOrder(kEvents));
    assert(view.widget.History().UndoSteps() == steps_before + 1);
    const uint64_t after = TestHash::HashCanvasPixels(*canvas);
    assert(after != before);
    assert(after == EngineOnlyHash(params, {points}));
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == before);
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == after);
    std::cout << "Teste 1: traço gigante guardado e pintado em fatias; documento, desfazer e ordem iguais. OK"
              << std::endl;
}

// Teste 2: uma tecla no meio da fila. Todos os pontos guardados são pintados ANTES de a tecla ser
// atendida; o soltar que vem depois fecha o traço normalmente.
void TestOtherInputFlushesFirst() {
    constexpr int kEvents = 8;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);

    const EnginePoints points = SendStroke(view, kEvents, 1, false, kShortReach);
    assert(CanvasStrokeQueue::PendingCount(view.widget) > 0);
    QKeyEvent key(QEvent::KeyPress, Qt::Key_F24, Qt::NoModifier);
    QApplication::sendEvent(&view.widget, &key);
    assert(CanvasStrokeQueue::PendingCount(view.widget) == 0);   // esvaziou dentro da entrega da tecla
    assert(view.widget.order == "B" + std::string(kEvents, 'p') + "K");
    assert(view.engine.IsInStroke());

    view.System(QEvent::MouseButtonRelease, SweepPoint(kShortReach, 1), Qt::NoButton);
    const bool done = WaitUntil([&view]() { return StrokeDone(view); });
    assert(done);
    (void)done;
    assert(view.widget.order == "B" + std::string(kEvents, 'p') + "KE");
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {points}));

    // Desfazer com fila pendente: o traço guardado termina antes, e é ele que o desfazer tira.
    const uint64_t one_stroke = TestHash::HashCanvasPixels(*canvas);
    const EnginePoints second = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(CanvasStrokeQueue::PendingCount(view.widget) > 0);
    view.widget.Undo();
    assert(CanvasStrokeQueue::PendingCount(view.widget) == 0);
    assert(!view.engine.IsInStroke());
    assert(TestHash::HashCanvasPixels(*canvas) == one_stroke);
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {points, second}));
    std::cout << "Teste 2: tecla e desfazer esperam a fila esvaziar; nada passa na frente do traço. OK" << std::endl;
}

// Teste 3: dois traços seguidos, o segundo começando com o primeiro ainda na fila. O aperto do
// segundo esvazia a fila do primeiro; os dois saem na ordem, como dois passos de desfazer.
void TestSecondStrokeWaitsForTheFirst() {
    constexpr int kEvents = 6;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);
    const size_t steps_before = view.widget.History().UndoSteps();

    const EnginePoints first = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(CanvasStrokeQueue::PendingCount(view.widget) > 0);
    const EnginePoints second = SendStroke(view, kEvents, 2, true, kShortReach);
    const bool done = WaitUntil([&view]() { return StrokeDone(view); });
    assert(done);
    (void)done;
    assert(view.widget.order == StrokeOrder(kEvents) + StrokeOrder(kEvents));
    assert(view.widget.History().UndoSteps() == steps_before + 2);
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {first, second}));
    std::cout << "Teste 3: o segundo traço começa depois de o primeiro terminar. OK" << std::endl;
}

// Teste 4: pincel médio e muitos eventos acumulados (600 px em 4K, o caso do registro de uso).
void TestMediumBacklogIsQueued() {
    constexpr int kEvents = 80;
    constexpr int kSweeps = 2;
    constexpr double kBrushPx = 600.0;
    constexpr int kMinPaints = 4;
    constexpr double kRingTolerancePx = 0.01;   // pixels do canvas
    const BrushParams params = OilReal(kBrushPx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);

    view.widget.paints.clear();
    const Clock::time_point begin = Clock::now();
    const EnginePoints points = SendStroke(view, kEvents, kSweeps, true);
    const double send_ms = MsBetween(begin, Clock::now());
    const size_t queued = CanvasStrokeQueue::PendingCount(view.widget);
    assert(queued > 0);
    // O anel do cursor já está onde a caneta parou, com o traço ainda por pintar.
    const Vec2 pen_at = points.back().pos;
    assert((CanvasBrushDragHandler::RingCenter(view.widget) - pen_at).Length() < kRingTolerancePx);
    const bool done = WaitUntil([&view]() { return StrokeDone(view); });
    assert(done);
    (void)done;
    const double total_ms = MsBetween(begin, Clock::now());
    double longest_frozen_ms = 0;
    Clock::time_point last = begin;
    for (const Clock::time_point& paint : view.widget.paints) {
        longest_frozen_ms = std::max(longest_frozen_ms, MsBetween(last, paint));
        last = paint;
    }
    std::cout << "  Óleo Real 600 px, 80 eventos: entregues em " << send_ms << " ms (" << queued
              << " na fila), traço pronto em " << total_ms << " ms, " << view.widget.paints.size()
              << " repinturas, maior intervalo sem repintura " << longest_frozen_ms << " ms" << std::endl;
    assert(static_cast<int>(view.widget.paints.size()) >= kMinPaints);
    assert(view.widget.order == StrokeOrder(kEvents));
    assert(!CanvasStrokeQueue::LiveCursor(view.widget).has_value());
    // Nenhum resto do anel pelo caminho: a tela das repinturas parciais é a de uma repintura inteira.
    QApplication::processEvents();
    const QImage on_screen = view.widget.screen()->grabWindow(view.widget.winId()).toImage();
    assert(on_screen.convertToFormat(QImage::Format_RGB32) ==
           view.widget.grab().toImage().convertToFormat(QImage::Format_RGB32));
    assert((CanvasBrushDragHandler::RingCenter(view.widget) - pen_at).Length() < kRingTolerancePx);
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {points}));
    std::cout << "Teste 4: fila de um pincel médio pintada em fatias; documento igual. OK" << std::endl;
}

// Teste 5: traço leve não forma fila (nada muda para o pincel comum).
void TestLightStrokeIsNotQueued() {
    constexpr int kEvents = 40;
    constexpr double kBrushPx = 12.0;
    const BrushParams params = PresetAt("builtin_pen", kBrushPx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);
    for (int i = 0; i <= kEvents; ++i) {
        const QPointF pos = SweepPoint(static_cast<double>(i) / (kEvents * kEvents), 1);
        view.System(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton);
        assert(CanvasStrokeQueue::PendingCount(view.widget) == 0);
        QApplication::processEvents();
    }
    view.System(QEvent::MouseButtonRelease, SweepPoint(1.0 / kEvents, 1), Qt::NoButton);
    assert(!view.engine.IsInStroke());   // terminou dentro do próprio soltar, sem fila
    assert(view.widget.order == StrokeOrder(kEvents));
    std::cout << "Teste 5: traço leve é pintado na hora, sem fila. OK" << std::endl;
}

// Teste 6: com o estabilizador ligado a fila não pode mexer no traço. Enquanto há movimentos
// guardados os tiques do estabilizador não rodam (a caneta já andou depois deles; um tique no meio
// daria um passo fora do relógio dos eventos e deixaria marca no traço). O documento é então o do
// motor sozinho, sem nenhum tique, byte a byte.
void TestStabilizerStrokeIsUnchangedByTheQueue() {
    constexpr int kEvents = 36;
    constexpr int kFirstPart = 24;       // movimentos entregues antes da pausa
    constexpr int kStabilizerLevel = 1;  // leve: a ponta acompanha a caneta e cada movimento pinta
    constexpr double kReach = 1.0;       // o risco inteiro: a fila dura bem mais que dois tiques
    constexpr int kTickProbeMs = 16;     // o intervalo do temporizador do estabilizador
    constexpr int kTicksToWait = 1;      // a condição só é conferida a cada duas voltas do laço
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    const uint64_t before = TestHash::HashCanvasPixels(*canvas);
    StrokeView view(canvas, params);
    view.engine.SetStabilizerLevel(kStabilizerLevel);

    // A caneta chega em duas levas, com o laço de eventos rodando entre elas: é aí que o
    // temporizador do estabilizador dispara com movimentos ainda guardados.
    EnginePoints points;
    const auto send_moves = [&](int from, int to) {
        for (int i = from; i <= to; ++i) {
            const QPointF pos = SweepPoint(kReach * i / kEvents, 1);
            view.System(i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton);
            points.emplace_back(view.widget.MapScreenToCanvas(pos), 1.0, 0.0, 0.0,
                                static_cast<double>(view.clock_ms));
        }
    };
    send_moves(0, kFirstPart);
    int probe_fires = 0;
    QTimer probe;
    probe.callOnTimeout([&probe_fires]() { ++probe_fires; });
    probe.start(kTickProbeMs);
    const bool waited = WaitUntil([&]() {
        return probe_fires >= kTicksToWait || CanvasStrokeQueue::PendingCount(view.widget) == 0;
    });
    assert(waited);
    (void)waited;
    probe.stop();
    assert(CanvasStrokeQueue::PendingCount(view.widget) > 0);   // os tiques dispararam com fila pendente
    send_moves(kFirstPart + 1, kEvents);
    view.System(QEvent::MouseButtonRelease, SweepPoint(kReach, 1), Qt::NoButton);

    const bool done = WaitUntil([&view]() { return StrokeDone(view); });
    assert(done);
    (void)done;
    assert(view.widget.order == StrokeOrder(kEvents));   // um tique no meio contaria um ponto a mais
    const uint64_t after = TestHash::HashCanvasPixels(*canvas);
    assert(after != before);
    assert(after == EngineOnlyHash(params, {points}, kStabilizerLevel));
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == before);
    std::cout << "Teste 6: com estabilizador, o traço guardado sai igual ao do motor sozinho. OK" << std::endl;
}

// Teste 7: com a opção das Preferências desligada não se forma fila: cada movimento é pintado
// dentro do próprio evento, como antes, e o traço termina no soltar. O documento é o mesmo.
void TestOptionOffPaintsInsideTheEvent() {
    constexpr int kEvents = 6;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);
    InputSettings input = view.widget.GetInputSettings();
    assert(input.stroke_queue);   // de fábrica, ligada
    input.stroke_queue = false;
    view.widget.SetInputSettings(input);

    const EnginePoints points = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(CanvasStrokeQueue::PendingCount(view.widget) == 0);
    assert(!view.engine.IsInStroke());   // terminou dentro do soltar
    assert(view.widget.order == StrokeOrder(kEvents));
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {points}));

    input.stroke_queue = true;           // religada, a fila volta a se formar
    view.widget.SetInputSettings(input);
    SendStroke(view, kEvents, 1, true, kShortReach);
    assert(CanvasStrokeQueue::PendingCount(view.widget) > 0);
    const bool done = WaitUntil([&view]() { return StrokeDone(view); });
    assert(done);
    (void)done;
    std::cout << "Teste 7: opção desligada pinta dentro do evento; religada, a fila volta. OK" << std::endl;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestGiantStrokeIsQueued();
    TestOtherInputFlushesFirst();
    TestSecondStrokeWaitsForTheFirst();
    TestMediumBacklogIsQueued();
    TestLightStrokeIsNotQueued();
    TestStabilizerStrokeIsUnchangedByTheQueue();
    TestOptionOffPaintsInsideTheEvent();
    std::cout << "StrokeQueueUi: todos os testes passaram." << std::endl;
    return 0;
}
