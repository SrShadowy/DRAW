// Sonda de medição (não é teste): os gestos que mudam a camada sem o motor de pincel, pela TELA de
// verdade (CanvasWidget: evento → camada → composição → pintura): Liquify, arraste de nó do
// Linework e setas do Mover. O arraste do Mover tem a sonda dele (move_window_probe).
//
//   evento = do envio de um evento até a tela repintar
//   rajada = vários eventos chegando antes de um quadro, dividido pelo número deles
//
// Uso: gesture_window_probe [lado_px] [eventos]   (padrão 4096 e 30)
#include "../src/brush/brush_engine.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_key_handler.hpp"
#include "../src/ui/canvas/canvas_liquify_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "canvas_pixel_hash.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultSheet = 4096;
constexpr int kDefaultEvents = 30;
constexpr int kWindowW = 1920;
constexpr int kWindowH = 1080;
constexpr double kFitMargin = 0.95;
constexpr int kBurstEvents = 8;
constexpr int kLineworkStrokes = 40;
constexpr int kLineworkNodes = 8;

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples.empty() ? 0.0 : samples[samples.size() / 2];
}

void FillLayer(Layer& layer, int side, int seed) {
    for (int ty = 0; ty * Tile::SIZE < side; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < side; ++tx) {
            Color32* data = layer.Grid().GetOrCreateTile(tx, ty)->Data();
            for (int i = 0; i < static_cast<int>(Tile::PIXEL_COUNT); ++i) {
                data[i] = Color32(uint8_t(i + tx), uint8_t(ty * 3 + seed * 40), uint8_t(i >> 8), 200);
            }
        }
    }
    layer.BumpRevision();
}

struct Scene {
    std::shared_ptr<Canvas> canvas;
    BrushEngine engine;
    Renderer renderer;
    std::unique_ptr<CanvasWidget> widget;

    explicit Scene(int side) : canvas(std::make_shared<Canvas>(side, side, 300.0)) {
        FillLayer(*canvas->ActiveLayer(), side, 0);
    }

    void Show(double zoom) {
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(kWindowW, kWindowH);
        widget->show();
        widget->SetZoom(static_cast<float>(zoom));
        widget->RecompositeAll();
        QApplication::processEvents();
    }

    void Send(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget.get(), &event);
    }

    [[nodiscard]] QPointF Screen(Vec2 at) const {
        const Vec2 s = widget->CanvasToScreen(at, Vec2(kWindowW * 0.5, kWindowH * 0.5));
        return QPointF(s.x, s.y);
    }
};

void Report(Scene& scene, const char* label, double zoom, int events, const std::function<void(int)>& step,
            const std::function<void()>& finish) {
    std::vector<double> event_ms;
    std::vector<double> burst_ms;
    int at = 0;
    for (int i = 0; i < events; ++i) {
        const auto t0 = Clock::now();
        step(++at);
        QApplication::processEvents();
        event_ms.push_back(Ms(t0));
    }
    for (int i = 0; i < events / kBurstEvents + 1; ++i) {
        const auto t0 = Clock::now();
        for (int b = 0; b < kBurstEvents; ++b) {
            step(++at);
        }
        QApplication::processEvents();
        burst_ms.push_back(Ms(t0) / kBurstEvents);
    }
    finish();
    std::printf("  %-22s zoom %3.0f%%: evento %6.1f ms | rajada %6.1f ms por evento | pixels %016llx\n", label,
                zoom * 100, Median(event_ms), Median(burst_ms),
                static_cast<unsigned long long>(TestHash::HashCanvasPixels(*scene.canvas)));
}

void MeasureLiquify(int side, int events, double zoom, double size) {
    Scene scene(side);
    BrushParams params = scene.engine.Params();
    params.size = size;
    scene.engine.SetParams(params);
    scene.Show(zoom);
    scene.widget->SetActiveTool(ToolId::Liquify);
    const Vec2 center(side / 2.0, side / 2.0);
    const auto at = [&](int i) { return scene.Screen(center + Vec2(i * 3 - 60, 20 * std::sin(i * 0.3))); };
    scene.Send(QEvent::MouseButtonPress, at(0), Qt::LeftButton);
    char label[64];
    std::snprintf(label, sizeof(label), "liquify %.0f px", size);
    Report(scene, label, zoom, events, [&](int i) { scene.Send(QEvent::MouseMove, at(i), Qt::LeftButton); },
           [&] {
               scene.Send(QEvent::MouseButtonRelease, at(0), Qt::NoButton);
               CanvasLiquifyHandler::Apply(*scene.widget);
           });
}

void MeasureLinework(int side, int events, double zoom, float weight) {
    Scene scene(side);
    Layer* layer = scene.canvas->AddLayer("L", LayerType::VectorLinework).get();
    LineworkStrokeId dragged = kInvalidStrokeId;
    for (int s = 0; s < kLineworkStrokes; ++s) {
        LineworkStroke stroke;
        for (int n = 0; n < kLineworkNodes; ++n) {
            ControlNode node;
            node.position = Vec2(side * (0.1 + 0.8 * n / (kLineworkNodes - 1)),
                                 side * (0.1 + 0.8 * s / kLineworkStrokes) + side * 0.02 * std::sin(n * 1.7 + s));
            node.weight = weight;
            node.color = Color32(uint8_t(s * 6), 20, uint8_t(255 - s * 6), 220);
            stroke.nodes.push_back(node);
        }
        const LineworkStrokeId id = layer->Linework()->AddStroke(std::move(stroke));
        dragged = s == kLineworkStrokes / 2 ? id : dragged;
    }
    RasterizeAllLinework(*layer->Linework(), layer->Grid());
    scene.canvas->SetActiveLayerIndex(1);
    scene.Show(zoom);
    scene.widget->SetActiveTool(ToolId::LineworkEdit);
    const Vec2 node = layer->Linework()->FindStroke(dragged)->nodes[kLineworkNodes / 2].position;
    if (zoom >= 1) {   // o nó no meio da vista
        const QPointF off = scene.Screen(node);
        scene.widget->SetViewportPan(Vec2(kWindowW * 0.5 - off.x(), kWindowH * 0.5 - off.y()));
    }
    const auto at = [&](int i) { return scene.Screen(node + Vec2(i * 1.5, i * 2.0)); };
    scene.Send(QEvent::MouseButtonPress, at(0), Qt::LeftButton);
    char label[64];
    std::snprintf(label, sizeof(label), "linework, linha %.0f px", weight);
    Report(scene, label, zoom, events, [&](int i) { scene.Send(QEvent::MouseMove, at(i), Qt::LeftButton); },
           [&] { scene.Send(QEvent::MouseButtonRelease, at(0), Qt::NoButton); });
}

void MeasureArrows(int side, int events, double zoom) {
    Scene scene(side);
    scene.Show(zoom);
    scene.widget->SetActiveTool(ToolId::Move);
    Report(scene, "setas do Mover", zoom, events, [&](int) { CanvasKeyHandler::Nudge(*scene.widget, 1, 0); }, [] {});
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const int side = argc > 1 ? std::atoi(argv[1]) : kDefaultSheet;
    const int events = argc > 2 ? std::atoi(argv[2]) : kDefaultEvents;
    const double fit = std::min(kWindowW, kWindowH) / static_cast<double>(side) * kFitMargin;
    std::printf("Gestos na tela %dx%d, folha %d x %d\n", kWindowW, kWindowH, side, side);
    for (const double zoom : {fit, 1.0}) {
        for (const double size : {200.0, 1000.0}) {
            MeasureLiquify(side, events, zoom, size);
        }
        for (const float weight : {4.0f, 40.0f}) {
            MeasureLinework(side, events, zoom, weight);
        }
        MeasureArrows(side, events, zoom);
    }
    return 0;
}
