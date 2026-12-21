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
//   soltar   = do soltar da caneta até a tela repintar (com a camada residente, a volta dos pixels)
//
// Uso: stroke_window_probe [lado_da_folha] [eventos]   (padrão 9999 e 12; a folha 9999² pede ~2 GB)
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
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

std::shared_ptr<Canvas> MakeSheet(int side) {
    auto canvas = std::make_shared<Canvas>(side, side, 300.0);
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
    double release_ms = 0;
};

void Send(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

EventTimes Paint(int side, double size, int events, double zoom) {
    const std::shared_ptr<Canvas> canvas = MakeSheet(side);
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
    EventTimes times;
    Send(widget, QEvent::MouseButtonPress, start, Qt::LeftButton);
    QApplication::processEvents();
    for (int i = 1; i <= events; ++i) {
        widget.ResetCounters();
        const QPointF pos(start.x() + i * step_px, start.y() + 4.0 * std::sin(i * 0.9));
        const auto t0 = Clock::now();
        Send(widget, QEvent::MouseMove, pos, Qt::LeftButton);
        QApplication::processEvents();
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
    Send(widget, QEvent::MouseButtonRelease, start, Qt::NoButton);
    QApplication::processEvents();
    times.release_ms = Ms(release0, Clock::now());
    return times;
}

void Report(const char* label, const EventTimes& t) {
    const double event = Median(t.event_ms);
    const double engine = Median(t.engine_ms);
    const double composite = Median(t.composite_ms);
    const double paint = Median(t.paint_ms);
    std::printf("    %-22s evento %7.1f ms | motor %7.1f | compor %6.1f | pintar %6.1f | soltar %7.1f ms   [carimbo %s%s, vista %s]\n",
                label, event, engine, composite, paint, t.release_ms, t.stamp_on_gpu ? "placa" : "proc.",
                t.resident ? " + camada residente" : "", t.view_on_gpu ? "placa" : "proc.");
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const int side = argc > 1 ? std::atoi(argv[1]) : kDefaultSheet;
    const int events = argc > 2 ? std::atoi(argv[2]) : kDefaultEvents;
    const double fit = std::min(kWindowW / static_cast<double>(side), kWindowH / static_cast<double>(side)) * kFitMargin;
    std::printf("Oleo Real na tela %dx%d, folha %d x %d cheia (1 camada), %d eventos, mediana por evento\n", kWindowW,
                kWindowH, side, side, events);
    std::printf("plataforma: %s\n", qPrintable(QGuiApplication::platformName()));
    for (double size : kBrushSizes) {
        for (const double zoom : {fit, 1.0}) {
            std::printf("  %4.0f px, zoom %.0f%%\n", size, zoom * 100);
            Gpu::Settings::Configure(false, false);
            Report("tudo no processador", Paint(side, size, events, zoom));
            Gpu::Settings::Configure(false, true);
            Report("carimbo pela placa", Paint(side, size, events, zoom));
            Gpu::Settings::Configure(true, true);
            Report("carimbo e vista", Paint(side, size, events, zoom));
        }
    }
    Gpu::Settings::Configure(false, false);
    return 0;
}
