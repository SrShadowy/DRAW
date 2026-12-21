// Sonda de medição (não é teste do CTest): um traço do Óleo Real pelo motor de sempre contra o
// mesmo traço com o carimbo pela placa de vídeo (F64d), nas folhas e tamanhos em que ele pesa.
// Mede o que o motor gasta por evento da caneta, já com a devolução dos pixels aos ladrilhos, e o
// quanto os dois documentos diferem. Não mede a composição nem a pintura da tela.
//
// Uso: oil_gpu_bench_probe [lado_da_folha] [eventos]   (padrão 9999 e 10; a folha 9999² cheia pede
//      ~1,6 GB de memória durante a medição: 400 MB por documento, mais as cópias do desfazer)
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/brush_gpu/gpu_dab_accelerator.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultSheet = 9999;
constexpr int kDefaultEvents = 10;
constexpr double kBrushSizes[] = {600, 1500, 5000};
// Cada evento anda esta fração do diâmetro (o Óleo Real carimba a cada 5% e sub-divide em 2,5%).
constexpr double kEventStepRatio = 0.1;

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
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

struct Run {
    std::vector<double> event_ms;
    double total_ms = 0;
    size_t dabs = 0;
    bool accelerated = false;
};

Run Paint(Canvas& canvas, int side, double size, int events, DabAccelerator* accelerator) {
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, size));
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    engine.SetDabAccelerator(accelerator);
    const double step = size * kEventStepRatio;
    const double x0 = side / 2.0 - step * events / 2.0;
    Run run;
    const auto begin = Clock::now();
    engine.BeginStroke(canvas, StrokePoint(Vec2(x0, side / 2.0), 1.0, 0.0, 0.0, 0.0));
    run.accelerated = engine.IsStrokeAccelerated();
    for (int i = 1; i <= events; ++i) {
        const StrokePoint point(Vec2(x0 + i * step, side / 2.0 + 40.0 * std::sin(i * 0.9)), 1.0, 0.0, 0.0, i * 16.0);
        const auto t0 = Clock::now();
        engine.UpdateStroke(canvas, point);
        run.event_ms.push_back(Ms(t0, Clock::now()));
    }
    run.dabs = engine.StrokeDabCount();
    engine.EndStroke(canvas);
    run.total_ms = Ms(begin, Clock::now());
    return run;
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

// Diferença por canal entre as camadas ativas, ladrilho a ladrilho.
void PrintDiff(const Canvas& a, const Canvas& b, int side) {
    long long different = 0;
    long long total = 0;
    int max_diff = 0;
    for (int ty = 0; ty * Tile::SIZE < side; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < side; ++tx) {
            const Tile* ta = a.ActiveLayer()->Grid().GetTile(tx, ty);
            const Tile* tb = b.ActiveLayer()->Grid().GetTile(tx, ty);
            if (!ta || !tb) {
                different += (ta != tb) ? static_cast<long long>(Tile::PIXEL_COUNT) : 0;
                continue;
            }
            const auto* pa = reinterpret_cast<const uint8_t*>(ta->Data());
            const auto* pb = reinterpret_cast<const uint8_t*>(tb->Data());
            for (size_t i = 0; i < Tile::BYTE_SIZE; ++i) {
                const int delta = std::abs(pa[i] - pb[i]);
                max_diff = std::max(max_diff, delta);
                total += delta;
                different += delta != 0 ? 1 : 0;
            }
        }
    }
    std::printf("           documentos: %lld canais diferentes, diferenca maxima %d, soma %lld\n", different, max_diff,
                total);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const int side = argc > 1 ? std::atoi(argv[1]) : kDefaultSheet;
    const int events = argc > 2 ? std::atoi(argv[2]) : kDefaultEvents;
    GpuDabAccelerator gpu;
    std::printf("Oleo Real, folha %d x %d cheia, %d eventos andando %.0f%% do diametro cada\n", side, side, events,
                kEventStepRatio * 100);
    for (double size : kBrushSizes) {
        std::shared_ptr<Canvas> by_cpu = MakeSheet(side);
        const Run cpu = Paint(*by_cpu, side, size, events, nullptr);
        std::shared_ptr<Canvas> by_gpu = MakeSheet(side);
        const Run fast = Paint(*by_gpu, side, size, events, &gpu);
        std::printf("  %4.0f px: processador %.1f ms por evento (traco %.0f ms, %zu carimbos)\n", size,
                    Median(cpu.event_ms), cpu.total_ms, cpu.dabs);
        if (!fast.accelerated) {
            std::printf("           a placa recusou o traco\n");
            continue;
        }
        std::printf("           placa       %.1f ms por evento (traco %.0f ms, %zu carimbos)\n",
                    Median(fast.event_ms), fast.total_ms, fast.dabs);
        PrintDiff(*by_cpu, *by_gpu, side);
    }
    return 0;
}
