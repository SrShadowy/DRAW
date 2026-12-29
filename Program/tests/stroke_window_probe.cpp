// Sonda de medição (não é teste do CTest): um traço do Óleo Real pela TELA de verdade do programa
// (CanvasWidget: evento da caneta → motor → composição → pintura), para saber onde o tempo de cada
// evento vai, com o carimbo e a vista pelo processador ou pela placa. É a medição que faltava para
// decidir o próximo passo do docs/GPU.md: as outras sondas medem só o motor ou só a vista.
//
// Cada evento é entregue e o laço de eventos roda até esvaziar, como numa sessão ao vivo. Tempos:
//   evento   = do envio do movimento até a tela acabar de repintar (o que a mão sente)
//   motor    = o passo do motor (carimbos; com a placa, já com a volta aos ladrilhos)
//   compor   = composição dos ladrilhos sujos (processador)
//   pintar   = o resto da repintura (conteúdo, sobreposições; com a camada residente, também a
//              espera pela placa terminar os carimbos do evento)
//   pior     = o evento mais demorado do traço (a mediana esconde a travada)
//   começo   = do encostar da caneta até a tela repintar (programas, texturas e o 1º carimbo)
//   arrastar = um passo de arrastar a tela, antes do traço, até repintar
//   soltar   = do soltar da caneta até o traço fechar e a tela repintar
//   parada   = a maior espera seguida da janela nesse meio tempo (o que a mão sente ao soltar): com
//              a camada residente, os pixels voltam em passos e a janela atende entre eles
//
// `pilha`: a camada riscada tem máscara e uma camada de Multiplicar por cima.
// `superficie`: "carimbo e vista" desenha direto na janela (F64b), sem voltar para a memória.
// `placa`: mede só "carimbo e vista", para repetir sem esperar o processador.
// `vazia`: a folha começa sem nada pintado, como num desenho novo.
// `repete`: mede o segundo traço, por cima de um igual (o que já ficou pronto do anterior conta).
// `frio`: não compila os programas da placa antes, como o DRAW faz ao abrir; mostra o 1º traço sem isso.
// Uso: stroke_window_probe [lado_da_folha] [eventos] [pilha] [superficie] [placa] [frio] [vazia] [repete]   (padrão 9999 e 12; a folha 9999² pede ~2 GB)
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_stroke_landing.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/gpu/gpu_context.hpp"
#include "../src/ui/gpu/gpu_dab_accelerator.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "../src/ui/gpu/gpu_surface_setup.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QWindow>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultSheet = 9999;
constexpr int kDefaultEvents = 12;
constexpr int kWindowW = 1920;
constexpr int kWindowH = 1080;
constexpr double kFitMargin = 0.95;
constexpr int kExposeWaitMs = 10000;
constexpr int kExposeSliceMs = 10;
constexpr int kPanSteps = 20;
constexpr float kPanStepPx = 7;   // em pixels de tela
constexpr double kEventStepRatio = 0.1;   // cada evento anda 10% do diâmetro
constexpr double kBrushSizes[] = {600, 1500, 5000};

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples.empty() ? 0.0 : samples[samples.size() / 2];
}

std::shared_ptr<Canvas> MakeSheet(int side, bool empty) {
    auto canvas = std::make_shared<Canvas>(side, side, 300.0);
    if (empty) {
        return canvas;
    }
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < side; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < side; ++tx) {
            Color32* data = layer->Grid().GetOrCreateTile(tx, ty)->Data();
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    data[y * Tile::SIZE + x] =
                        Color32(static_cast<uint8_t>(128 + 100 * std::sin(gx / 37.0)),
                                static_cast<uint8_t>(128 + 100 * std::sin(gy / 53.0)),
                                static_cast<uint8_t>((gx + gy) / 16), 255);
                }
            }
        }
    }
    layer->BumpRevision();
    return canvas;
}

// A tela de verdade, somando o tempo de cada repintura e a composição que ela fez.
class TimedCanvas : public CanvasWidget {
public:
    using CanvasWidget::CanvasWidget;
    double paint_ms = 0;
    double composite_ms = 0;
    int paints = 0;

    void ResetCounters() {
        paint_ms = 0;
        composite_ms = 0;
        paints = 0;
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        const double composite_before = PerfMonitor().LastCompositeMs();
        const auto t0 = Clock::now();
        CanvasWidget::paintEvent(event);
        paint_ms += Ms(t0, Clock::now());
        // O monitor guarda só a última composição: conta quando ela mudou nesta repintura.
        const double composite_now = PerfMonitor().LastCompositeMs();
        if (composite_now != composite_before) {
            composite_ms += composite_now;
        }
        ++paints;
    }
};

struct EventTimes {
    std::vector<double> event_ms;
    std::vector<double> engine_ms;
    std::vector<double> composite_ms;
    std::vector<double> paint_ms;
    bool stamp_on_gpu = false;
    bool view_on_gpu = false;
    bool resident = false;
    double press_ms = 0;
    double release_ms = 0;
    double release_block_ms = 0;
    double release_engine_ms = 0;   // fim do traço: volta dos pixels, histórico e composição
    double release_paint_ms = 0;    // repintura da tela inteira
    double release_gpu_ms = 0;      // o que a placa ainda devia
    bool release_deferred = false;  // a repintura tinha ficado para o quadro seguinte
    std::vector<double> pan_ms;
};

// A superfície não espera a placa: sem isto a medição não contaria o trabalho dela.
void FinishGpu() {
    Gpu::Context* context = Gpu::Context::WasCreated() ? Gpu::Context::Shared() : nullptr;
    if (context && context->MakeCurrent()) {
        context->Gl()->glFinish();
        context->DoneCurrent();
    }
}

void Send(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

// Máscara na camada riscada e uma camada de Multiplicar por cima, as duas cobrindo a folha.
void AddStack(Canvas& canvas) {
    Layer& painted = *canvas.ActiveLayer();
    const size_t painted_index = canvas.ActiveLayerIndex();
    painted.EnableMask(true);
    Layer& above = *canvas.AddLayer("multiplicar");
    above.SetBlendMode(BlendMode::Multiply);
    for (int ty = 0; ty * Tile::SIZE < canvas.Height(); ++ty) {
        for (int tx = 0; tx * Tile::SIZE < canvas.Width(); ++tx) {
            std::fill_n(painted.MaskGrid().GetOrCreateTile(tx, ty)->Data(), Tile::PIXEL_COUNT, Color32(0, 0, 0, 90));
            std::fill_n(above.Grid().GetOrCreateTile(tx, ty)->Data(), Tile::PIXEL_COUNT, Color32(200, 220, 255, 120));
        }
    }
    canvas.SetActiveLayerIndex(painted_index);
}

EventTimes Paint(int side, double size, int events, double zoom, bool stack, bool empty, bool again) {
    const std::shared_ptr<Canvas> canvas = MakeSheet(side, empty);
    if (stack) {
        AddStack(*canvas);
    }
    BrushEngine engine;
    Renderer renderer;
    TimedCanvas widget(canvas, engine, renderer);
    widget.resize(kWindowW, kWindowH);
    widget.show();
    // A janela só repinta depois de exposta; num servidor gráfico de verdade isso chega depois do show().
    for (int waited = 0; waited < kExposeWaitMs && !(widget.windowHandle() && widget.windowHandle()->isExposed());
         waited += kExposeSliceMs) {
        DrawTest::PumpEventsFor(kExposeSliceMs);
    }
    widget.SetActiveTool(ToolId::Pen);
    engine.SetParams(DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, size));
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    widget.SetZoom(static_cast<float>(zoom));
    widget.RecompositeAll();
    QApplication::processEvents();

    const double step_px = size * kEventStepRatio * zoom;   // em pixels de tela
    const QPointF start(kWindowW / 2.0 - step_px * events / 2.0, kWindowH / 2.0);
    const auto position = [&](int i) { return QPointF(start.x() + i * step_px, start.y() + 4.0 * std::sin(i * 0.9)); };
    if (again) {
        Send(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
        for (int i = 1; i <= events; ++i) {
            Send(widget, QEvent::MouseMove, position(i), Qt::LeftButton);
            QApplication::processEvents();
        }
        Send(widget, QEvent::MouseButtonRelease, start, Qt::NoButton);
        QApplication::processEvents();
        FinishGpu();
    }
    EventTimes times;
    for (int i = 1; i <= kPanSteps; ++i) {
        const auto t0 = Clock::now();
        widget.SetViewportPan(Vec2(i * kPanStepPx, i * kPanStepPx));
        widget.repaint();   // no Wayland o update() esperaria o próximo quadro do compositor
        QApplication::processEvents();
        FinishGpu();
        times.pan_ms.push_back(Ms(t0, Clock::now()));
    }
    widget.SetViewportPan(Vec2(0, 0));
    QApplication::processEvents();
    const auto press0 = Clock::now();
    Send(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
    QApplication::processEvents();
    FinishGpu();
    times.press_ms = Ms(press0, Clock::now());
    for (int i = 1; i <= events; ++i) {
        widget.ResetCounters();
        const QPointF pos = position(i);
        const auto t0 = Clock::now();
        Send(widget, QEvent::MouseMove, pos, Qt::LeftButton);
        QApplication::processEvents();
        FinishGpu();
        times.event_ms.push_back(Ms(t0, Clock::now()));
        times.engine_ms.push_back(widget.PerfMonitor().LastDabMs());
        times.composite_ms.push_back(widget.composite_ms);
        times.paint_ms.push_back(std::max(0.0, widget.paint_ms - widget.composite_ms));
    }
    const Gpu::Status status = Gpu::Settings::CurrentStatus();
    times.stamp_on_gpu = status.stamp == Gpu::Backend::OpenGl;
    times.view_on_gpu = status.view == Gpu::Backend::OpenGl;
    times.resident = status.stamp_reason.contains(QStringLiteral("camada na placa"));
    // Soltar a caneta: com a camada residente é aqui que os pixels voltam para os ladrilhos e a
    // região riscada inteira é recomposta.
    const auto release0 = Clock::now();
    widget.ResetCounters();
    Send(widget, QEvent::MouseButtonRelease, start, Qt::NoButton);
    const auto release1 = Clock::now();
    times.release_block_ms = Ms(release0, release1);
    while (CanvasStrokeLanding::Active(widget)) {
        const auto t0 = Clock::now();
        QApplication::processEvents(QEventLoop::WaitForMoreEvents);
        times.release_block_ms = std::max(times.release_block_ms, Ms(t0, Clock::now()));
    }
    const auto last_events = Clock::now();
    QApplication::processEvents();
    times.release_deferred = widget.paints == 0;
    if (times.release_deferred) {
        widget.repaint();   // no Wayland o update() pode esperar o próximo quadro do compositor
    }
    const auto release2 = Clock::now();
    FinishGpu();
    const auto release3 = Clock::now();
    times.release_ms = Ms(release0, release3);
    times.release_block_ms = std::max(times.release_block_ms, Ms(last_events, release3));
    times.release_engine_ms = Ms(release0, release1);
    times.release_paint_ms = Ms(release1, release2);
    times.release_gpu_ms = Ms(release2, release3);
    return times;
}

void Report(const char* label, const EventTimes& t) {
    const double event = Median(t.event_ms);
    const double engine = Median(t.engine_ms);
    const double composite = Median(t.composite_ms);
    const double paint = Median(t.paint_ms);
    std::printf("    %-22s comeco %6.1f | evento %7.1f ms (pior %.1f) | motor %7.1f | compor %6.1f | pintar %6.1f | soltar %7.1f, parada %5.1f (fim %.1f, tela %.1f, placa %.1f%s) | arrastar %5.1f ms   [carimbo %s%s, vista %s]\n",
                label, t.press_ms, event, *std::max_element(t.event_ms.begin(), t.event_ms.end()), engine, composite, paint, t.release_ms, t.release_block_ms, t.release_engine_ms, t.release_paint_ms,
                t.release_gpu_ms, t.release_deferred ? ", adiada" : "", Median(t.pan_ms), t.stamp_on_gpu ? "placa" : "proc.",
                t.resident ? " + camada residente" : "", t.view_on_gpu ? "placa" : "proc.");
}

} // namespace

int main(int argc, char** argv) {
    const auto asked = [&](std::string_view word) { return std::find(argv + 1, argv + argc, word) != argv + argc; };
    if (asked("superficie")) {
        Gpu::RequestSharedContexts();
    }
    QApplication app(argc, argv);
    const int side = argc > 1 ? std::atoi(argv[1]) : kDefaultSheet;
    const int events = argc > 2 ? std::atoi(argv[2]) : kDefaultEvents;
    const bool stack = asked("pilha");
    const bool empty = asked("vazia");
    const bool again = asked("repete");
    const double fit = std::min(kWindowW / static_cast<double>(side), kWindowH / static_cast<double>(side)) * kFitMargin;
    std::printf("Oleo Real na tela %dx%d, folha %d x %d %s (%s), %d eventos, mediana por evento\n", kWindowW,
                kWindowH, side, side, empty ? "vazia" : "cheia", stack ? "mascara e Multiplicar acima" : "1 camada", events);
    std::printf("plataforma: %s\n", qPrintable(QGuiApplication::platformName()));
    for (double size : kBrushSizes) {
        for (const double zoom : {fit, 1.0}) {
            std::printf("  %4.0f px, zoom %.0f%%\n", size, zoom * 100);
            if (!asked("placa")) {
                Gpu::Settings::Configure(false, false);
                Report("tudo no processador", Paint(side, size, events, zoom, stack, empty, again));
                Gpu::Settings::Configure(false, true);
                Report("carimbo pela placa", Paint(side, size, events, zoom, stack, empty, again));
            }
            Gpu::Settings::Configure(true, true);
            if (GpuDabAccelerator* accelerator = asked("frio") ? nullptr : GpuDabAccelerator::Shared()) {
                accelerator->WarmUp();
            }
            Report("carimbo e vista", Paint(side, size, events, zoom, stack, empty, again));
        }
    }
    Gpu::Settings::Configure(false, false);
    return 0;
}
