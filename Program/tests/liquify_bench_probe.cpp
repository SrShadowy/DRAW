// F22 — medidor do liquify. NÃO é teste do CTest: imprime o tempo por evento do gesto (carimbar o
// campo + redesenhar as camadas), o tempo de aplicar e o pico de memória, para pincéis de 100 e
// 500 px em 1, 4 e 12 camadas. Só o núcleo (sem compor a tela). Rodar no build Release:
//   ./build/Desktop_Release/liquify_bench_probe
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/liquify/liquify_session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kCanvasWidth = 4000;
constexpr int kCanvasHeight = 3000;
// Área pintada de cada camada: 2048 × 2048 px (64 ladrilhos, 16 MB por camada).
constexpr int kPaintedTiles = 8;
constexpr int kPaintedOriginTile = 2;
constexpr int kEvents = 60;         // eventos de movimento do gesto
constexpr double kEventStepPx = 12; // quanto o ponteiro anda por evento
constexpr double kBytesPerMb = 1024.0 * 1024.0;

void FillLayer(Layer& layer, int seed) {
    for (int ty = kPaintedOriginTile; ty < kPaintedOriginTile + kPaintedTiles; ++ty) {
        for (int tx = kPaintedOriginTile; tx < kPaintedOriginTile + kPaintedTiles; ++tx) {
            Tile* tile = layer.Grid().GetOrCreateTile(tx, ty);
            Color32* pixels = tile->Data();
            for (int i = 0; i < static_cast<int>(Tile::PIXEL_COUNT); ++i) {
                const int x = i & Tile::COORD_MASK;
                const int y = i >> Tile::COORD_SHIFT;
                pixels[i] = Color32(static_cast<uint8_t>(x + seed), static_cast<uint8_t>(y * 3 + seed),
                                    static_cast<uint8_t>(x ^ y), static_cast<uint8_t>(128 + ((x + y + seed) & 127)));
            }
            tile->MarkDirty();
        }
    }
}

// Pico de memória residente do processo, em MB (Linux; 0 onde não há /proc).
double PeakRssMb() {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            return std::stod(line.substr(6)) / 1024.0;
        }
    }
    return 0;
}

double MsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void Measure(int layer_count, double brush_px, LiquifyMode mode = LiquifyMode::Push, double distortion = 0) {
    Canvas canvas(kCanvasWidth, kCanvasHeight, 300);
    std::vector<int> ids;
    for (int i = 0; i < layer_count; ++i) {
        Layer* layer = canvas.AddLayer("Camada").get();
        FillLayer(*layer, i * 17);
        ids.push_back(layer->Id());
    }
    HistoryManager history;
    LiquifySession session;
    if (!session.Begin(canvas, ids)) {
        std::printf("nao abriu a sessao\n");
        return;
    }
    LiquifyBrush brush;
    brush.mode = mode;
    brush.distortion = distortion;
    brush.size_px = brush_px;
    brush.strength = 1;

    const Vec2 start(900, 1000);
    std::vector<double> times;
    session.Press(canvas, brush, start, 1);
    for (int i = 1; i <= kEvents; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        session.Move(canvas, brush, start + Vec2(kEventStepPx * i, kEventStepPx * i / 2), 1);
        times.push_back(MsSince(t0));
    }
    session.Release();
    std::sort(times.begin(), times.end());
    double total = 0;
    for (const double t : times) {
        total += t;
    }

    constexpr double kHalf = 0.5;
    const auto adjust_start = std::chrono::steady_clock::now();
    session.Adjust(canvas, kHalf);
    std::printf("ajustar %6.2f ms | ", MsSince(adjust_start));
    session.Adjust(canvas, 1);

    const size_t field_bytes = session.FieldMemoryBytes();
    const auto apply_start = std::chrono::steady_clock::now();
    session.Apply(canvas, history);
    const double apply_ms = MsSince(apply_start);
    std::printf("%2d camada(s), pincel %3.0f px: evento medio %6.2f ms, mediana %6.2f, pior %6.2f | aplicar %7.1f ms | "
                "campo %5.2f MB | passo de desfazer %6.1f MB | pico RSS %6.0f MB\n",
                layer_count, brush_px, total / static_cast<double>(times.size()), times[times.size() / 2],
                times.back(), apply_ms, static_cast<double>(field_bytes) / kBytesPerMb,
                static_cast<double>(history.CurrentMemoryBytes()) / kBytesPerMb, PeakRssMb());
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    std::printf("Liquify: canvas %dx%d, %d eventos de %.0f px por gesto (Empurrar, forca 100%%)\n", kCanvasWidth,
                kCanvasHeight, kEvents, kEventStepPx);
    for (const int layers : {1, 4, 12}) {
        for (const double brush : {100.0, 500.0}) {
            Measure(layers, brush);
        }
    }
    std::printf("Pinceis grandes, 1 camada: Cristais, Empurrar com distorcao 100%% e Empurrar\n");
    for (const double brush : {500.0, 2000.0}) {
        Measure(1, brush, LiquifyMode::Crystals);
        Measure(1, brush, LiquifyMode::Push, 1);
        Measure(1, brush);
    }
    return 0;
}
