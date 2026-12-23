// Sonda de medição (não é teste): arrastar camadas com o Mover pela TELA de verdade (CanvasWidget:
// evento → deslocamento → composição → pintura). A move_bench_probe mede só a ferramenta.
//
//   evento = do envio de um movimento até a tela repintar
//   rajada = o mesmo para vários movimentos chegando antes de um quadro (mouse mais rápido que a
//            tela), dividido pelo número de movimentos
//
// `cheia`: ladrilhos sem nenhum pixel vazio. `desenho`: um círculo por camada, com ladrilhos de
// borda quase vazios, como num desenho comum.
// Uso: move_window_probe [camadas] [lado_px] [eventos]   (padrão 3, 4096 e 30)
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_selection_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultLayers = 3;
constexpr int kDefaultSheet = 4096;
constexpr int kDefaultEvents = 30;
constexpr int kWindowW = 1920;
constexpr int kWindowH = 1080;
constexpr double kFitMargin = 0.95;
constexpr int kBurstMoves = 8;
constexpr double kDrawingRadiusRatio = 0.3;

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples.empty() ? 0.0 : samples[samples.size() / 2];
}

void FillLayer(Layer& layer, int side, bool full, int index) {
    const double radius = side * kDrawingRadiusRatio;
    for (int ty = 0; ty * Tile::SIZE < side; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < side; ++tx) {
            Color32* data = nullptr;
            for (int i = 0; i < static_cast<int>(Tile::PIXEL_COUNT); ++i) {
                const double x = tx * Tile::SIZE + i % Tile::SIZE - side / 2.0;
                const double y = ty * Tile::SIZE + i / Tile::SIZE - side / 2.0;
                if (!full && x * x + y * y > radius * radius) {
                    continue;
                }
                data = data ? data : layer.Grid().GetOrCreateTile(tx, ty)->Data();
                data[i] = Color32(uint8_t(i + tx), uint8_t(ty * 3 + index * 40), uint8_t(i >> 8), 200);
            }
        }
    }
    layer.BumpRevision();
}

void Send(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &event);
}

void Measure(int layers, int side, int events, bool full, double zoom) {
    auto canvas = std::make_shared<Canvas>(side, side, 300.0);
    std::vector<int> ids;
    for (int l = 0; l < layers; ++l) {
        Layer* layer = l == 0 ? canvas->ActiveLayer() : canvas->AddLayer("L").get();
        FillLayer(*layer, side, full, l);
        ids.push_back(layer->Id());
    }
    BrushEngine engine;
    Renderer renderer;
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(kWindowW, kWindowH);
    widget.show();
    widget.SetActiveTool(ToolId::Move);
    CanvasSelectionHandler::SetLayerSelectionProvider(widget, [ids] { return ids; });
    widget.SetZoom(static_cast<float>(zoom));
    widget.RecompositeAll();
    QApplication::processEvents();

    QPointF pos(kWindowW / 2.0, kWindowH / 2.0);
    Send(widget, QEvent::MouseButtonPress, pos, Qt::LeftButton);
    const auto step = [&] {
        pos += QPointF(3, 2);
        Send(widget, QEvent::MouseMove, pos, Qt::LeftButton);
    };
    std::vector<double> event_ms;
    std::vector<double> burst_ms;
    for (int i = 0; i < events; ++i) {
        const auto t0 = Clock::now();
        step();
        widget.repaint();
        event_ms.push_back(Ms(t0));
    }
    for (int i = 0; i < events / kBurstMoves + 1; ++i) {
        const auto t0 = Clock::now();
        for (int m = 0; m < kBurstMoves; ++m) {
            step();
        }
        widget.repaint();
        burst_ms.push_back(Ms(t0) / kBurstMoves);
    }
    const auto t0 = Clock::now();
    Send(widget, QEvent::MouseButtonRelease, pos, Qt::NoButton);
    widget.repaint();
    std::printf("  %-8s zoom %3.0f%%: evento %6.1f ms | rajada %6.1f ms por movimento | soltar %6.1f ms\n",
                full ? "cheia" : "desenho", zoom * 100, Median(event_ms), Median(burst_ms), Ms(t0));
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const int layers = argc > 1 ? std::atoi(argv[1]) : kDefaultLayers;
    const int side = argc > 2 ? std::atoi(argv[2]) : kDefaultSheet;
    const int events = argc > 3 ? std::atoi(argv[3]) : kDefaultEvents;
    const double fit = std::min(kWindowW, kWindowH) / static_cast<double>(side) * kFitMargin;
    std::printf("Mover na tela %dx%d, folha %d x %d, %d camadas\n", kWindowW, kWindowH, side, side, layers);
    for (const bool full : {true, false}) {
        for (const double zoom : {fit, 1.0}) {
            Measure(layers, side, events, full, zoom);
        }
    }
    return 0;
}
