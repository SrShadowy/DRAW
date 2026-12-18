// Traço pesado: a tela acompanha o motor em vez de esperar o evento da caneta acabar.
//
// Os eventos chegam ao canvas um atrás do outro, sem volta ao laço de eventos entre eles, como
// acontece quando o motor é mais lento que a caneta e a fila do sistema acumula. Antes da mudança
// nenhuma repintura acontecia enquanto a fila não esvaziasse.
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "canvas_pixel_hash.hpp"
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

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kSheetW = 3840;
constexpr int kSheetH = 2160;
constexpr int kWidgetW = 1280;
constexpr int kWidgetH = 720;
constexpr float kFitZoom = 0.3f;   // a folha inteira cabe na janela
constexpr const char* kOilRealId = "builtin_oil_pigment";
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

double MsBetween(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

BrushParams PresetParams(const std::string& id) {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == id) {
            return preset.params;
        }
    }
    assert(false && "preset padrão não encontrado");
    return BrushParams{};
}

// Folha pintada por inteiro, como um quadro em andamento (a mesma do `--bench sweep_oil_real`).
std::shared_ptr<Canvas> MakePaintedSheet() {
    constexpr int kRedBase = 40;
    constexpr int kRedStep = 9;
    constexpr int kGreenBase = 90;
    constexpr int kGreenStep = 7;
    constexpr uint8_t kBlue = 170;
    auto canvas = std::make_shared<Canvas>(kSheetW, kSheetH, 300.0);
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            Tile* tile = layer->Grid().GetOrCreateTile(tx, ty);
            std::fill_n(tile->Data(), Tile::PIXEL_COUNT,
                        Color32(static_cast<uint8_t>(kRedBase + tx * kRedStep),
                                static_cast<uint8_t>(kGreenBase + ty * kGreenStep), kBlue, 255));
        }
    }
    layer->BumpRevision();
    return canvas;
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

    StrokeView(const std::shared_ptr<Canvas>& canvas, const BrushParams& params)
        : widget(canvas, engine, renderer) {
        widget.resize(kWidgetW, kWidgetH);
        widget.show();
        const bool exposed = WaitUntilExposed(widget);
        assert(exposed);
        (void)exposed;
        widget.SetActiveTool(ToolId::Pen);
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        widget.SetZoom(kFitZoom);
        widget.RecompositeAll();
        QApplication::processEvents();
    }
};

void SendMouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

// Ponto `t` (0..1) de um risco em ziguezague que atravessa a folha `sweeps` vezes, em pixels de tela.
QPointF SweepPoint(double t, int sweeps) {
    const double sheet_w = kSheetW * static_cast<double>(kFitZoom);
    const double sheet_h = kSheetH * static_cast<double>(kFitZoom);
    const double left = (kWidgetW - sheet_w) * 0.5;
    const double top = (kWidgetH - sheet_h) * 0.5;
    const double along = t * sweeps;
    const int lap = std::min(sweeps - 1, static_cast<int>(along));
    const double in_lap = along - lap;
    const double x = (lap % 2 == 0) ? in_lap : 1.0 - in_lap;
    return QPointF(left + sheet_w * x, top + sheet_h * t);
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

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestGiantBrushSweep();
    TestMediumBrushBacklog();
    TestLightStrokeUntouched();
    std::cout << "HeavyStrokePresent: todos os testes passaram." << std::endl;
    return 0;
}
