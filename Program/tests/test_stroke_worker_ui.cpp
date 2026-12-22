// Pincelada em segundo plano (prova de conceito; opção experimental das Preferências ou
// DRAW_STROKE_WORKER=1): o traço de pigmento é pintado por um trabalhador numa geração privada do
// documento. A silhueta do gesto só entra se o cálculo passar do limite (traço curto não a pisca),
// a tinta exata chega aos poucos, e no fim fica UM passo de desfazer por traço. Os bytes têm de
// ser os do traço pintado na hora.
#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "stroke_queue_fixture.hpp"

#include <QElapsedTimer>
#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>

using namespace Draw;
using namespace DrawTest::HeavyStroke;
using namespace DrawTest::StrokeQueue;

namespace {

constexpr const char* kWorkerEnv = "DRAW_STROKE_WORKER";

bool Pending(const StrokeView& view) {
    return CanvasStrokeHandler::WorkerStrokePending(view.widget);
}

// A cena dos testes da fila, sem os ganchos da sala (com eles o traço segue o caminho de sempre)
// e anotando em `order` quando a pincelada é publicada (F) em relação às teclas (K).
struct WorkerView : StrokeView {
    WorkerView(const std::shared_ptr<Canvas>& canvas, const BrushParams& params) : StrokeView(canvas, params) {
        widget.SetCoopEditHooks({});
        QObject::connect(&widget, &CanvasWidget::strokeFinished, &widget, [this]() { widget.order += 'F'; });
    }
};

void WaitPublished(StrokeView& view) {
    const bool published = WaitUntil([&view]() { return !Pending(view); });
    assert(published);
    (void)published;
}

void SendKey(StrokeView& view, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(&view.widget, &press);
}

// Teste 1: o traço gigante sai da thread da janela. Os eventos voltam na hora e o traço começa
// sem silhueta; quando o cálculo passa do limite, a silhueta do gesto entra, enquanto a tinta
// chega aos poucos (sem passo de desfazer ainda), a janela atende o laço de eventos o tempo todo,
// e o resultado final é byte a byte o do motor sozinho, num passo de desfazer só.
void TestGiantStrokeRunsOffTheWindowThread() {
    constexpr int kEvents = 8;
    constexpr int kLoopProbeMs = 5;
    constexpr int kMinLoopTurns = 20;
    constexpr double kMaxSendShare = 0.2;   // entregar os eventos custa uma fração do traço
    constexpr double kMaxLoopGapShare = 0.2;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    const uint64_t before = TestHash::HashCanvasPixels(*canvas);
    WorkerView view(canvas, params);
    const size_t steps_before = view.widget.History().UndoSteps();

    int loop_turns = 0;
    double longest_gap_ms = 0;
    QElapsedTimer since_turn;
    QTimer probe;
    probe.callOnTimeout([&]() {
        ++loop_turns;
        longest_gap_ms = std::max(longest_gap_ms, static_cast<double>(since_turn.nsecsElapsed()) / 1e6);
        since_turn.restart();
    });

    const Clock::time_point begin = Clock::now();
    const EnginePoints points = SendStroke(view, kEvents, 1, false);
    const double send_ms = MsBetween(begin, Clock::now());
    assert(Pending(view));
    assert(!view.engine.IsInStroke());                         // o motor da janela nem foi usado
    assert(TestHash::HashCanvasPixels(*canvas) == before);     // nada foi pintado dentro dos eventos
    assert(view.widget.CoopStrokes().ActiveCount() == 0);      // o traço começa sem silhueta
    assert(CanvasStrokeHandler::StrokeBusy(view.widget));      // o salvamento automático espera
    assert(view.widget.History().UndoSteps() == steps_before);

    since_turn.start();
    probe.start(kLoopProbeMs);
    // A silhueta só entra quando o motor mostra que o gesto não é curto: o tempo gasto a pintar
    // passa do limite. Até lá, a janela segue atendendo o laço de eventos.
    const Clock::time_point preview_begin = Clock::now();
    const bool previewed = WaitUntil([&]() { return view.widget.CoopStrokes().ActiveCount() == 1; });
    assert(previewed);
    const double preview_ms = MsBetween(preview_begin, Clock::now());
    // A caneta sai da mesa: a silhueta vai até o fim do gesto.
    view.System(QEvent::MouseButtonRelease, SweepPoint(1.0, 1), Qt::NoButton);
    // A tinta chega antes de o traço acabar: o documento já mudou e a pincelada segue pendente,
    // ainda sem passo de desfazer.
    const bool shown_early = WaitUntil([&]() {
        return TestHash::HashCanvasPixels(*canvas) != before || !Pending(view);
    });
    assert(shown_early && Pending(view));
    (void)shown_early;
    assert(view.widget.History().UndoSteps() == steps_before);
    // A espera dura: o aviso aparece no canto do canvas e some quando o resultado é publicado.
    const CanvasBusyOverlay* notice = view.widget.BusyOverlay();
    const bool noticed = WaitUntil([&]() { return notice->IsBusy() || !Pending(view); });
    assert(noticed && notice->IsBusy() && notice->Source() == BusySource::Stroke);
    (void)noticed;
    WaitPublished(view);
    assert(!notice->IsBusy());
    probe.stop();
    const double total_ms = MsBetween(begin, Clock::now());
    std::cout << "  Óleo Real 5000 px, 8 eventos: entregues em " << send_ms << " ms, silhueta depois de "
              << preview_ms << " ms de cálculo, resultado exato em " << total_ms
              << " ms; laço de eventos atendido " << loop_turns << " vezes, maior intervalo "
              << longest_gap_ms << " ms" << std::endl;
    assert(send_ms <= total_ms * kMaxSendShare);
    assert(loop_turns >= kMinLoopTurns);
    assert(longest_gap_ms <= total_ms * kMaxLoopGapShare);

    const uint64_t after = TestHash::HashCanvasPixels(*canvas);
    assert(after != before);
    assert(after == EngineOnlyHash(params, {points}));
    assert(view.widget.CoopStrokes().ActiveCount() == 0);      // a silhueta saiu com a publicação
    assert(!CanvasStrokeHandler::StrokeBusy(view.widget));
    assert(view.widget.History().UndoSteps() == steps_before + 1);
    assert(view.widget.order == "F");
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == before);
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == after);
    std::cout << "Teste 1: silhueta no limite, tinta aos poucos, documento e desfazer certos, janela livre. OK"
              << std::endl;
}

// Teste 2: o que espera a pincelada e o que não espera. A roda (zoom) não espera: a vista muda e
// a pincelada segue. Com o traço já solto, uma tecla só é atendida depois de o resultado ser
// publicado. Com a caneta ainda na mesa, a tecla encerra o traço ali; uma tecla só modificadora
// (Shift) não encerra nada.
void TestOtherInputWaitsForTheStroke() {
    constexpr int kEvents = 6;
    constexpr int kWheelNotch = 120;
    const BrushParams params = OilReal(kMaxBrushSizePx);

    const std::shared_ptr<Canvas> released_canvas = MakePaintedSheet();
    WorkerView released(released_canvas, params);
    const EnginePoints released_points = SendStroke(released, kEvents, 1, true, kShortReach);
    assert(Pending(released));
    const double zoom_before = released.widget.ViewportZoom();
    const QPointF wheel_at(kWidgetW * 0.5, kWidgetH * 0.5);
    QWheelEvent wheel(wheel_at, released.widget.mapToGlobal(wheel_at), QPoint(), QPoint(0, kWheelNotch),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&released.widget, &wheel);
    assert(released.widget.ViewportZoom() != zoom_before);   // o zoom foi atendido
    assert(Pending(released));                               // sem esperar a pincelada
    SendKey(released, Qt::Key_F24);
    assert(!Pending(released));                // publicada dentro da entrega da tecla
    assert(released.widget.order == "FK");     // a publicação veio antes da tecla
    assert(TestHash::HashCanvasPixels(*released_canvas) == EngineOnlyHash(params, {released_points}));

    const std::shared_ptr<Canvas> held_canvas = MakePaintedSheet();
    WorkerView held(held_canvas, params);
    const EnginePoints held_points = SendStroke(held, kEvents, 1, false, kShortReach);
    SendKey(held, Qt::Key_Shift);
    assert(Pending(held) && CanvasStrokeHandler::StrokeOpen(held.widget));   // modificadora não encerra
    SendKey(held, Qt::Key_F24);
    assert(!Pending(held) && !CanvasStrokeHandler::StrokeOpen(held.widget));
    assert(held.widget.order == "KFK");
    assert(TestHash::HashCanvasPixels(*held_canvas) == EngineOnlyHash(params, {held_points}));
    std::cout << "Teste 2: o zoom não espera; a tecla espera a pincelada e, com a caneta na mesa, encerra o traço. OK" << std::endl;
}

// Teste 3: traços encadeados. O segundo traço começa com o primeiro ainda sendo calculado (o
// aperto não espera), os dois são publicados na ordem, cada um com seu passo de desfazer, e o
// resultado é o dos dois pintados em sequência. Desfazer, a reta do Shift e qualquer transação no
// documento esperam a pincelada; clique em outro painel e troca de documento não esperam.
void TestChainedStrokesAndWaits() {
    constexpr int kEvents = 6;
    constexpr double kMaxChainedSendShare = 0.25;   // riscar o 2º traço custa uma fração do cálculo
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    const uint64_t before = TestHash::HashCanvasPixels(*canvas);
    WorkerView view(canvas, params);
    const size_t steps_before = view.widget.History().UndoSteps();

    const Clock::time_point begin = Clock::now();
    const EnginePoints first = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(Pending(view));
    const std::size_t silhouettes_before_second = view.widget.CoopStrokes().ActiveCount();
    const Clock::time_point second_begin = Clock::now();
    const EnginePoints second = SendStroke(view, kEvents, 2, true, kShortReach);
    const double second_send_ms = MsBetween(second_begin, Clock::now());
    assert(Pending(view));
    assert(view.widget.History().UndoSteps() == steps_before);   // o 1º ainda nem foi publicado
    // O 2º traço já se sabe que vai esperar: a silhueta dele entra na hora, mesmo que o gesto
    // seja curto (o 1º só a ganha se o cálculo dele passar do limite).
    assert(view.widget.CoopStrokes().ActiveCount() == silhouettes_before_second + 1);
    WaitPublished(view);
    const double total_ms = MsBetween(begin, Clock::now());
    std::cout << "  dois traços seguidos: o 2º foi riscado em " << second_send_ms << " ms com o 1º pendente; os dois prontos em "
              << total_ms << " ms" << std::endl;
    assert(second_send_ms <= total_ms * kMaxChainedSendShare);
    assert(view.widget.order == "FF");
    assert(view.widget.History().UndoSteps() == steps_before + 2);
    const uint64_t both = EngineOnlyHash(params, {first, second});
    const uint64_t only_first = EngineOnlyHash(params, {first});
    assert(TestHash::HashCanvasPixels(*canvas) == both);
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == only_first);   // o retrato do 2º é o fim do 1º
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == before);
    view.widget.Redo();
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == both);

    const EnginePoints third = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(Pending(view));
    view.widget.Undo();   // espera a pincelada e é ela que sai
    assert(!Pending(view));
    assert(TestHash::HashCanvasPixels(*canvas) == both);
    view.widget.Redo();
    const uint64_t three = EngineOnlyHash(params, {first, second, third});
    assert(TestHash::HashCanvasPixels(*canvas) == three);

    // Clique com Shift é a reta: não entra na fila do trabalhador, espera a pincelada.
    const EnginePoints fourth = SendStroke(view, kEvents, 2, true, kShortReach);
    assert(Pending(view));
    const QPointF shift_at = SweepPoint(kShortReach, 1);
    qt_handleMouseEvent(view.widget.windowHandle(), shift_at, view.widget.mapToGlobal(shift_at), Qt::LeftButton,
                        Qt::LeftButton, QEvent::MouseButtonPress, Qt::ShiftModifier, view.clock_ms += kEventStepMs);
    assert(!Pending(view));
    qt_handleMouseEvent(view.widget.windowHandle(), shift_at, view.widget.mapToGlobal(shift_at), Qt::NoButton,
                        Qt::LeftButton, QEvent::MouseButtonRelease, Qt::ShiftModifier, view.clock_ms += kEventStepMs);
    assert(WaitUntil([&view]() { return StrokeDone(view) && !Pending(view); }));

    // Uma transação no documento da pincelada (qualquer edição) espera por ela antes de mexer.
    SendStroke(view, kEvents, 1, true, kShortReach);
    assert(Pending(view));
    {
        DocumentTransaction edit(*canvas, view.widget.History(), "edição de teste");
        assert(!Pending(view));
    }

    // Clique em outro widget (um painel qualquer) não espera.
    SendStroke(view, kEvents, 2, true, kShortReach);
    assert(Pending(view));
    QWidget panel;
    QMouseEvent panel_click(QEvent::MouseButtonPress, QPointF(1, 1), QPointF(1, 1), Qt::LeftButton, Qt::LeftButton,
                            Qt::NoModifier);
    QApplication::sendEvent(&panel, &panel_click);
    assert(Pending(view));

    // Trocar de documento não espera nem interrompe: a pincelada termina no documento em que
    // começou, com o passo de desfazer no histórico dele.
    const std::shared_ptr<HistoryManager> old_history = view.widget.HistoryShared();
    const size_t old_steps = old_history->UndoSteps();
    const uint64_t before_switch = TestHash::HashCanvasPixels(*canvas);
    view.widget.SetCanvas(std::make_shared<Canvas>(kSheetW, kSheetH, 300.0), std::make_shared<HistoryManager>());
    assert(Pending(view));
    WaitPublished(view);
    assert(TestHash::HashCanvasPixels(*canvas) != before_switch);
    assert(old_history->UndoSteps() == old_steps + 1);
    assert(view.widget.History().UndoSteps() == 0);   // o documento novo não ganhou nada
    (void)fourth;
    std::cout << "Teste 3: traços encadeados; desfazer, reta e edição esperam; painel e troca de documento não. OK"
              << std::endl;
}

// Teste 4: com o estabilizador ligado o resultado continua o do motor sozinho (os tiques não
// rodam enquanto há pontos por pintar).
void TestStabilizerStrokeMatches() {
    constexpr int kEvents = 8;
    constexpr int kStabilizerLevel = 5;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    WorkerView view(canvas, params);
    view.engine.SetStabilizerLevel(kStabilizerLevel);
    const EnginePoints points = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(Pending(view));
    WaitPublished(view);
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {points}, kStabilizerLevel));
    std::cout << "Teste 4: com estabilizador, a pincelada sai igual à do motor sozinho. OK" << std::endl;
}

// Teste 5: o que a prova não cobre segue o caminho de sempre: pincel que não é de pigmento, traço
// com os ganchos da sala instalados, e tudo com a chave desligada. A opção das Preferências liga.
void TestUncoveredCasesStayOnTheUsualPath() {
    constexpr int kEvents = 4;
    constexpr double kPenPx = 12.0;
    const std::shared_ptr<Canvas> pen_canvas = MakePaintedSheet();
    WorkerView pen(pen_canvas, PresetAt("builtin_pen", kPenPx));
    SendStroke(pen, kEvents, 1, true, kShortReach);
    assert(!Pending(pen));
    assert(WaitUntil([&pen]() { return StrokeDone(pen); }));

    const BrushParams oil = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> room_canvas = MakePaintedSheet();
    StrokeView room(room_canvas, oil);   // com os ganchos da sala da cena
    const EnginePoints room_points = SendStroke(room, kEvents, 1, true, kShortReach);
    assert(!Pending(room));
    assert(WaitUntil([&room]() { return StrokeDone(room); }));
    assert(TestHash::HashCanvasPixels(*room_canvas) == EngineOnlyHash(oil, {room_points}));

    qunsetenv(kWorkerEnv);
    const std::shared_ptr<Canvas> off_canvas = MakePaintedSheet();
    WorkerView off(off_canvas, oil);
    const EnginePoints off_points = SendStroke(off, kEvents, 1, true, kShortReach);
    assert(!Pending(off));
    assert(WaitUntil([&off]() { return StrokeDone(off); }));
    assert(TestHash::HashCanvasPixels(*off_canvas) == EngineOnlyHash(oil, {off_points}));

    // Sem a variável de ambiente, a opção das Preferências liga a pincelada em segundo plano.
    InputSettings input = off.widget.GetInputSettings();
    assert(!input.stroke_worker);   // de fábrica, desligada
    input.stroke_worker = true;
    off.widget.SetInputSettings(input);
    const EnginePoints on_points = SendStroke(off, kEvents, 2, true, kShortReach);
    assert(Pending(off));
    WaitPublished(off);
    assert(TestHash::HashCanvasPixels(*off_canvas) == EngineOnlyHash(oil, {off_points, on_points}));
    qputenv(kWorkerEnv, "1");
    std::cout << "Teste 5: pincel comum, sala e chave desligada seguem o caminho de sempre; a opção liga. OK" << std::endl;
}

// Teste 6: um lote de progresso entregue antes de a pincelada ser encerrada à força não pode
// prender o aviso. Sem isto, o traço seguinte só apareceria no fim (nenhum progresso anunciado).
void TestProgressAnnouncesAgainAfterAForcedSettle() {
    constexpr int kEvents = 8;
    constexpr int kSettleDelayMs = 120;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    WorkerView view(canvas, params);

    const EnginePoints first = SendStroke(view, kEvents, 1, true, kShortReach);
    assert(Pending(view));
    // O laço de eventos fica parado: o trabalhador entrega um lote e o aviso espera na fila.
    std::this_thread::sleep_for(std::chrono::milliseconds(kSettleDelayMs));
    SendKey(view, Qt::Key_F24);   // encerra, espera e publica sem passar pela recolha do lote
    assert(!Pending(view));
    const uint64_t after_first = TestHash::HashCanvasPixels(*canvas);
    assert(after_first == EngineOnlyHash(params, {first}));
    QApplication::processEvents();   // a recolha atrasada roda agora, já sem pincelada pendente
    assert(TestHash::HashCanvasPixels(*canvas) == after_first);

    // O segundo traço precisa voltar a anunciar progresso: a tinta chega antes do resultado.
    const EnginePoints second = SendStroke(view, kEvents, 2, true, kShortReach);
    assert(Pending(view));
    const bool shown_early = WaitUntil([&]() {
        return TestHash::HashCanvasPixels(*canvas) != after_first || !Pending(view);
    });
    assert(shown_early && Pending(view));
    (void)shown_early;
    WaitPublished(view);
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, {first, second}));
    std::cout << "Teste 6: depois de um encerramento à força, o traço seguinte volta a mostrar a tinta. OK"
              << std::endl;
}

// Teste 7: publicar o resultado nunca recua o relógio de secagem do documento (Canvas: nunca
// recua). O retrato do trabalhador pode ser mais velho que um avanço feito na geração viva.
void TestPublicationNeverRewindsTheWetClock() {
    constexpr int kEvents = 6;
    constexpr int kExtraDrySteps = 2;
    const BrushParams params = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    WorkerView view(canvas, params);

    const uint32_t before = canvas->WetClock();
    SendStroke(view, kEvents, 1, true, kShortReach);
    assert(Pending(view));
    for (int i = 0; i < kExtraDrySteps; ++i) {
        canvas->AdvanceWetClock();
    }
    const uint32_t advanced = canvas->WetClock();
    assert(advanced > before);
    WaitPublished(view);
    assert(canvas->WetClock() >= advanced);
    std::cout << "Teste 7: publicar não recua o relógio de secagem. OK" << std::endl;
}

// Teste 8: o retrato do histórico dividido com a grade viva não pode mudar quando um traço
// seguinte escreve por cima. O traço da caneta é síncrono e cai no mesmo ladrilho do Óleo.
void TestHistorySnapshotsSurviveLaterEdits() {
    constexpr int kEvents = 6;
    constexpr double kPenPx = 48.0;
    const BrushParams oil = OilReal(kMaxBrushSizePx);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    WorkerView view(canvas, oil);
    const uint64_t before = TestHash::HashCanvasPixels(*canvas);

    SendStroke(view, kEvents, 1, true, kShortReach);
    WaitPublished(view);
    const uint64_t after_oil = TestHash::HashCanvasPixels(*canvas);
    assert(after_oil != before);

    view.engine.SetParams(PresetAt("builtin_pen", kPenPx));   // não é pigmento: caminho de sempre
    SendStroke(view, kEvents, 2, true, kShortReach);
    assert(!Pending(view));
    assert(WaitUntil([&view]() { return StrokeDone(view); }));
    const uint64_t after_pen = TestHash::HashCanvasPixels(*canvas);
    assert(after_pen != after_oil);

    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == after_oil);
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == before);
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == after_oil);
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == after_pen);
    std::cout << "Teste 8: o retrato do histórico sobrevive a um traço posterior. OK" << std::endl;
}

// Teste 9: um traço curto depois de um pesado não pisca a silhueta. O tempo que conta é o do
// traço em curso (o do anterior não empresta); a tinta chega e o desfazer volta ao estado de
// depois do traço pesado.
void TestShortStrokeAfterHeavyOneShowsNoSilhouette() {
    constexpr int kEvents = 6;
    constexpr double kShortReachNow = 0.03;   // ~100 px de folha: um traço de verdade curto
    const BrushParams heavy = OilReal(kMaxBrushSizePx);
    const BrushParams light = OilReal(48.0);
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    WorkerView view(canvas, heavy);

    SendStroke(view, kEvents, 1, true, kShortReach);
    WaitPublished(view);
    const uint64_t after_heavy = TestHash::HashCanvasPixels(*canvas);
    const size_t steps_after_heavy = view.widget.History().UndoSteps();
    assert(steps_after_heavy == 1);

    view.engine.SetParams(light);
    SendStroke(view, kEvents, 2, true, kShortReachNow);
    assert(Pending(view));
    bool flashed = view.widget.CoopStrokes().ActiveCount() != 0;
    const bool published = WaitUntil([&]() {
        flashed = flashed || view.widget.CoopStrokes().ActiveCount() != 0;
        return !Pending(view);
    });
    assert(published && !flashed);
    (void)published;
    assert(view.widget.History().UndoSteps() == steps_after_heavy + 1);
    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == after_heavy);
    std::cout << "Teste 9: traço curto depois de um pesado não mostra silhueta. OK" << std::endl;
}

} // namespace

int main(int argc, char** argv) {
    // Este teste é do caminho do processador (pincelada em segundo plano): com a placa
    // forçada pelo ambiente o traço não passa por ele. Lido uma vez por processo: antes de tudo.
    qunsetenv(Gpu::kStampEnvironmentVariable);
    QApplication app(argc, argv);
    qputenv(kWorkerEnv, "1");
    TestGiantStrokeRunsOffTheWindowThread();
    TestOtherInputWaitsForTheStroke();
    TestChainedStrokesAndWaits();
    TestStabilizerStrokeMatches();
    TestUncoveredCasesStayOnTheUsualPath();
    TestProgressAnnouncesAgainAfterAForcedSettle();
    TestPublicationNeverRewindsTheWetClock();
    TestHistorySnapshotsSurviveLaterEdits();
    TestShortStrokeAfterHeavyOneShowsNoSilhouette();
    qunsetenv(kWorkerEnv);
    std::cout << "StrokeWorkerUi: todos os testes passaram." << std::endl;
    return 0;
}
