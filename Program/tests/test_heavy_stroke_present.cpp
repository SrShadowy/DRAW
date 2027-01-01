// Traço pesado: a tela acompanha o motor em vez de esperar o evento da caneta acabar.
//
// Os eventos chegam ao canvas um atrás do outro, sem volta ao laço de eventos entre eles, como
// acontece quando o motor é mais lento que a caneta e a fila do sistema acumula. Antes da mudança
// nenhuma repintura acontecia enquanto a fila não esvaziasse.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "canvas_pixel_hash.hpp"
#include "heavy_stroke_scene.hpp"
#include "event_wait.hpp"

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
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

namespace {

// A tela não pode ficar parada por mais que esta parte do traço (antes: o traço inteiro, 1,0).
constexpr double kMaxFrozenShare = 0.4;
constexpr int kMinPaintsDuringStroke = 4;

// A janela só repinta depois de exposta, e num servidor gráfico de verdade isso chega um pouco
// depois do show(). Espera pela condição, com teto.
bool WaitUntilExposed(QWidget& widget) {
    constexpr int kWaitMs = 10000;
    constexpr int kSliceMs = 10;
    QElapsedTimer waited;
    waited.start();
    while (!widget.windowHandle() || !widget.windowHandle()->isExposed()) {
        if (waited.elapsed() > kWaitMs) {
            return false;
        }
        DrawTest::PumpEventsFor(kSliceMs);
    }
    return true;
}

// O canvas de verdade, anotando quando cada repintura termina.
class TimedCanvas : public CanvasWidget {
public:
    using CanvasWidget::CanvasWidget;
    std::vector<Clock::time_point> paints;

protected:
    void paintEvent(QPaintEvent* event) override {
        CanvasWidget::paintEvent(event);
        paints.push_back(Clock::now());
    }
};

struct StrokeView {
    BrushEngine engine;
    Renderer renderer;
    TimedCanvas widget;

    // `visible` falso: a janela nunca aparece e, por isso, nunca repinta (o caminho de antes).
    StrokeView(const std::shared_ptr<Canvas>& canvas, const BrushParams& params, bool visible = true)
        : widget(canvas, engine, renderer) {
        widget.resize(kWidgetW, kWidgetH);
        if (visible) {
            widget.show();
            const bool exposed = WaitUntilExposed(widget);
            assert(exposed);
            (void)exposed;
        }
        widget.SetActiveTool(ToolId::Pen);
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        widget.SetZoom(kFitZoom);
        widget.RecompositeAll();
        QApplication::processEvents();
    }
};

void SendMouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons, quint64 timestamp = 0) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    ev.setTimestamp(timestamp);
    QApplication::sendEvent(&target, &ev);
}

struct StrokeTiming {
    double total_ms = 0;
    double longest_frozen_ms = 0;   // maior intervalo do traço sem uma repintura terminar
    int paints = 0;
};

// Risca `events` movimentos seguidos, sem devolver o controle ao laço de eventos entre eles.
// `canvas_points` recebe os pontos como o motor os vê.
StrokeTiming RunBackloggedStroke(StrokeView& view, int events, int sweeps, std::vector<Vec2>& canvas_points) {
    view.widget.paints.clear();
    const auto point_at = [&](int i) {
        return SweepPoint(static_cast<double>(i) / events, sweeps);
    };
    const Clock::time_point begin = Clock::now();
    for (int i = 0; i <= events; ++i) {
        const QPointF pos = point_at(i);
        canvas_points.push_back(view.widget.MapScreenToCanvas(pos));
        SendMouse(view.widget, i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton);
    }
    SendMouse(view.widget, QEvent::MouseButtonRelease, point_at(events), Qt::NoButton);
    const Clock::time_point end = Clock::now();

    StrokeTiming timing;
    timing.total_ms = MsBetween(begin, end);
    Clock::time_point last = begin;
    for (const Clock::time_point& paint : view.widget.paints) {
        timing.longest_frozen_ms = std::max(timing.longest_frozen_ms, MsBetween(last, paint));
        last = paint;
        ++timing.paints;
    }
    timing.longest_frozen_ms = std::max(timing.longest_frozen_ms, MsBetween(last, end));
    return timing;
}

// O mesmo traço direto no motor, sem janela: os mesmos pontos, na mesma ordem.
uint64_t EngineOnlyHash(const BrushParams& params, const std::vector<Vec2>& points) {
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(230, 40, 40, 255));
    engine.BeginStroke(*canvas, StrokePoint(points.front(), 1.0, 0.0, 0.0, 0.0));
    for (size_t i = 1; i < points.size(); ++i) {
        engine.UpdateStroke(*canvas, StrokePoint(points[i], 1.0, 0.0, 0.0, 0.0));
    }
    engine.EndStroke(*canvas);
    return TestHash::HashCanvasPixels(*canvas);
}

void AssertScreenKeptUp(const StrokeTiming& timing, const char* what) {
    std::cout << "  " << what << ": " << timing.total_ms << " ms, " << timing.paints
              << " repinturas no meio, maior intervalo sem repintura " << timing.longest_frozen_ms
              << " ms" << std::endl;
    assert(timing.paints >= kMinPaintsDuringStroke);
    assert(timing.longest_frozen_ms <= timing.total_ms * kMaxFrozenShare);
    (void)what;
}

// Teste 1: Óleo Real de 5000 px, 8 eventos de ponta a ponta numa folha 3840×2160 (o cenário do
// `--bench sweep_oil_real`): cada evento são vários carimbos de folha inteira.
void TestGiantBrushSweep() {
    constexpr int kEvents = 8;
    BrushParams params = PresetParams(kOilRealId);
    params.size = kMaxBrushSizePx;
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    const uint64_t before = TestHash::HashCanvasPixels(*canvas);
    StrokeView view(canvas, params);

    // A sala acompanha o traço pelos ganchos: a ordem deles não pode mudar.
    std::string room_calls;
    CanvasWidget::CoopEditHooks hooks;
    hooks.stroke_begin = [&](int, const BrushParams&, Color32, const StrokePoint&) { room_calls += 'B'; };
    hooks.stroke_point = [&](const StrokePoint&) { room_calls += 'p'; };
    hooks.stroke_end = [&](int, const std::unordered_map<uint64_t, TilePtr>& old_tiles) {
        room_calls += old_tiles.empty() ? 'e' : 'E';
    };
    view.widget.SetCoopEditHooks(hooks);

    const size_t steps_before = view.widget.History().UndoSteps();
    std::vector<Vec2> points;
    const StrokeTiming timing = RunBackloggedStroke(view, kEvents, 1, points);
    AssertScreenKeptUp(timing, "Óleo Real 5000 px, 8 eventos");

    assert(!view.engine.IsInStroke());
    // O tempo de carimbo do HUD é o do motor: menor que o evento inteiro, que agora repinta no meio.
    assert(view.widget.PerfMonitor().LastDabMs() > 0.0);
    assert(view.widget.PerfMonitor().LastDabMs() < timing.total_ms);
    assert(room_calls == "B" + std::string(kEvents, 'p') + "E");
    assert(view.widget.History().UndoSteps() == steps_before + 1);

    const uint64_t after = TestHash::HashCanvasPixels(*canvas);
    assert(after != before);
    assert(after == EngineOnlyHash(params, points));

    view.widget.Undo();
    assert(TestHash::HashCanvasPixels(*canvas) == before);
    view.widget.Redo();
    assert(TestHash::HashCanvasPixels(*canvas) == after);
    std::cout << "Teste 1: pincel gigante repinta durante o traço; documento, desfazer e ganchos da sala iguais. OK"
              << std::endl;
}

// Teste 2: pincel médio e muitos eventos acumulados (o caso do registro de uso: 600 px em 4K,
// centenas de carimbos por traço). Nenhum evento sozinho demora, a fila inteira sim.
void TestMediumBrushBacklog() {
    constexpr int kEvents = 80;
    constexpr int kSweeps = 2;
    constexpr double kBrushPx = 600.0;
    BrushParams params = PresetParams(kOilRealId);
    params.size = kBrushPx;
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);

    std::vector<Vec2> points;
    const StrokeTiming timing = RunBackloggedStroke(view, kEvents, kSweeps, points);
    AssertScreenKeptUp(timing, "Óleo Real 600 px, 80 eventos acumulados");
    assert(TestHash::HashCanvasPixels(*canvas) == EngineOnlyHash(params, points));
    std::cout << "Teste 2: fila de eventos de um pincel médio repinta no meio; documento igual. OK" << std::endl;
}

// Teste 3: traço leve não ganha repintura no meio do evento (nada muda para o pincel comum).
void TestLightStrokeUntouched() {
    constexpr int kEvents = 8;
    constexpr double kBrushPx = 12.0;
    BrushParams params = PresetParams("builtin_pen");
    params.size = kBrushPx;
    const std::shared_ptr<Canvas> canvas = MakePaintedSheet();
    StrokeView view(canvas, params);

    view.widget.paints.clear();
    SendMouse(view.widget, QEvent::MouseButtonPress, SweepPoint(0.0, 1), Qt::LeftButton);
    QApplication::processEvents();
    for (int i = 1; i <= kEvents; ++i) {
        const size_t paints_before = view.widget.paints.size();
        SendMouse(view.widget, QEvent::MouseMove, SweepPoint(static_cast<double>(i) / (kEvents * kEvents), 1),
                  Qt::LeftButton);
        assert(view.widget.paints.size() == paints_before);   // a repintura fica para o laço de eventos
        QApplication::processEvents();
        assert(view.widget.paints.size() > paints_before);
    }
    SendMouse(view.widget, QEvent::MouseButtonRelease, SweepPoint(1.0 / kEvents, 1), Qt::NoButton);
    QApplication::processEvents();
    std::cout << "Teste 3: traço leve repinta só pelo laço de eventos, como antes. OK" << std::endl;
}

// Teste 4: forma automática com o pincel gigante. Segurar a caneta no fim de um risco reto desfaz
// o traço à mão e o redesenha como reta: é um traço inteiro pintado dentro do soltar, e a tela tem
// de acompanhá-lo. O documento é o mesmo de uma janela que nunca repinta. É o caminho com a opção de
// pintar em fatias desligada; em fatias, quem confere é o AutoShapeRedraw.
void TestAutoShapeRedrawPresents() {
    constexpr int kEvents = 8;
    constexpr double kReach = 0.3;
    constexpr quint64 kStepMs = 8;
    constexpr quint64 kHoldStepMs = kDefaultAutoShapeHoldMs / 2;   // três paradas: mais que o tempo de segurar
    constexpr int kHoldEvents = 3;
    BrushParams params = PresetParams(kOilRealId);
    params.size = kMaxBrushSizePx;
    // Risca, segura e solta; devolve quantas repinturas aconteceram durante o soltar.
    const auto draw_held_line = [](StrokeView& view) {
        InputSettings input = view.widget.GetInputSettings();
        input.stroke_queue = false;
        view.widget.SetInputSettings(input);
        quint64 clock = 0;
        QPointF pos;
        for (int i = 0; i <= kEvents; ++i) {
            pos = SweepPoint(kReach * i / kEvents, 1);
            SendMouse(view.widget, i == 0 ? QEvent::MouseButtonPress : QEvent::MouseMove, pos, Qt::LeftButton,
                      clock += kStepMs);
        }
        for (int i = 0; i < kHoldEvents; ++i) {
            SendMouse(view.widget, QEvent::MouseMove, pos, Qt::LeftButton, clock += kHoldStepMs);
        }
        const size_t paints_before = view.widget.paints.size();
        SendMouse(view.widget, QEvent::MouseButtonRelease, pos, Qt::NoButton, clock += kStepMs);
        return static_cast<int>(view.widget.paints.size() - paints_before);
    };

    const std::shared_ptr<Canvas> shown_canvas = MakePaintedSheet();
    const uint64_t before = TestHash::HashCanvasPixels(*shown_canvas);
    StrokeView shown(shown_canvas, params);
    const int paints_in_release = draw_held_line(shown);
    std::cout << "  forma automática, Óleo Real 5000 px: " << paints_in_release << " repinturas durante o redesenho"
              << std::endl;
    assert(paints_in_release >= kMinPaintsDuringStroke);

    const std::shared_ptr<Canvas> hidden_canvas = MakePaintedSheet();
    StrokeView hidden(hidden_canvas, params, false);
    const int hidden_paints = draw_held_line(hidden);
    assert(hidden_paints == 0);
    (void)hidden_paints;
    assert(TestHash::HashCanvasPixels(*shown_canvas) != before);
    assert(TestHash::HashCanvasPixels(*shown_canvas) == TestHash::HashCanvasPixels(*hidden_canvas));
    std::cout << "Teste 4: o redesenho da forma automática repinta no meio; documento igual. OK" << std::endl;
}

// Teste 5: reta do Shift com o pincel gigante. O clique com Shift pinta a reta inteira, do fim do
// último traço até o clique, dentro do próprio aperto; a tela tem de acompanhar.
void TestShiftLinePresents() {
    constexpr double kFirstReach = 0.05;   // um toque curto só para a reta ter de onde sair
    BrushParams params = PresetParams(kOilRealId);
    params.size = kMaxBrushSizePx;
    // Toca a folha, solta e clica longe com Shift; devolve as repinturas durante o clique.
    const auto draw_shift_line = [](StrokeView& view) {
        SendMouse(view.widget, QEvent::MouseButtonPress, SweepPoint(0.0, 1), Qt::LeftButton);
        SendMouse(view.widget, QEvent::MouseMove, SweepPoint(kFirstReach, 1), Qt::LeftButton);
        SendMouse(view.widget, QEvent::MouseButtonRelease, SweepPoint(kFirstReach, 1), Qt::NoButton);
        const QPointF far = SweepPoint(1.0, 1);
        const size_t paints_before = view.widget.paints.size();
        QMouseEvent click(QEvent::MouseButtonPress, far, far, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
        QApplication::sendEvent(&view.widget, &click);
        const int paints = static_cast<int>(view.widget.paints.size() - paints_before);
        QMouseEvent release(QEvent::MouseButtonRelease, far, far, Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
        QApplication::sendEvent(&view.widget, &release);
        return paints;
    };

    const std::shared_ptr<Canvas> shown_canvas = MakePaintedSheet();
    StrokeView shown(shown_canvas, params);
    const size_t steps_before = shown.widget.History().UndoSteps();
    const int paints_in_click = draw_shift_line(shown);
    std::cout << "  reta do Shift, Óleo Real 5000 px: " << paints_in_click << " repinturas durante a reta" << std::endl;
    assert(paints_in_click >= kMinPaintsDuringStroke);
    assert(shown.widget.History().UndoSteps() == steps_before + 2);   // o toque e a reta

    const std::shared_ptr<Canvas> hidden_canvas = MakePaintedSheet();
    StrokeView hidden(hidden_canvas, params, false);
    draw_shift_line(hidden);
    assert(TestHash::HashCanvasPixels(*shown_canvas) == TestHash::HashCanvasPixels(*hidden_canvas));
    std::cout << "Teste 5: a reta do Shift repinta no meio; documento igual. OK" << std::endl;
}

} // namespace

int main(int argc, char** argv) {
    // Este teste é do caminho do processador (traço lento repinta no meio): com a placa
    // forçada pelo ambiente o traço não passa por ele. Lido uma vez por processo: antes de tudo.
    qunsetenv(Gpu::kStampEnvironmentVariable);
    QApplication app(argc, argv);
    TestGiantBrushSweep();
    TestMediumBrushBacklog();
    TestLightStrokeUntouched();
    TestAutoShapeRedrawPresents();
    TestShiftLinePresents();
    std::cout << "HeavyStrokePresent: todos os testes passaram." << std::endl;
    return 0;
}
