// Sonda de medição (não é teste do CTest): quanto cada pincel de fábrica custa hoje no processador,
// por evento da caneta, em três tamanhos. Serve para decidir em que ordem vale levar os pincéis
// para a placa de vídeo (docs/GPU.md, P5): sem este número a ordem seria palpite.
//
// Cada pincel risca um traço reto numa folha cheia; cada evento anda 10% do diâmetro. O tempo é o
// do motor (BrushEngine::UpdateStroke), sem composição nem tela. Para cada pincel a sonda diz
// também o que o traço usa e o que falta para a placa aceitá-lo hoje.
//
// Uso: brush_cost_probe [lado_da_folha] [eventos] [pigmento|comum] [trecho do nome]   (padrão 6000 e 8; a folha 6000² pede ~400 MB)
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/dab_capabilities.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/brush_gpu/gpu_dab_accelerator.hpp"

#include <QApplication>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultSheet = 6000;
constexpr int kDefaultEvents = 8;
constexpr double kBrushSizes[] = {600, 1500, 5000};
constexpr double kEventStepRatio = 0.1;
// Pincel que passa disto num evento já está medido: os eventos seguintes só gastariam tempo.
constexpr double kSlowEventMs = 1500;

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

struct Cost {
    double event_ms = 0;   // mediana por evento
    size_t dabs = 0;       // carimbos do traço inteiro
    int events = 0;        // eventos de fato medidos
    double begin_ms = 0;   // BeginStroke (pela placa: preparar a camada e as texturas do traço)
    double end_ms = 0;     // EndStroke (pela placa: devolver os pixels e soltar as texturas)
};

// `accelerator`: nullptr mede o processador; senão, o traço é oferecido à placa (o tempo inclui a
// volta dos pixels aos ladrilhos a cada evento, como no traço sem camada residente).
Cost Measure(const BrushParams& base, double size, int side, int events, DabAccelerator* accelerator = nullptr) {
    const std::shared_ptr<Canvas> canvas = MakeSheet(side);
    BrushParams params = base;
    params.size = size;
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    engine.SetDabAccelerator(accelerator);
    const double step = size * kEventStepRatio;
    const double x0 = side / 2.0 - step * events / 2.0;
    const auto begin0 = Clock::now();
    engine.BeginStroke(*canvas, StrokePoint(Vec2(x0, side / 2.0), 1.0, 0.0, 0.0, 0.0));
    const double begin_ms = Ms(begin0, Clock::now());
    std::vector<double> samples;
    for (int i = 1; i <= events; ++i) {
        const StrokePoint point(Vec2(x0 + i * step, side / 2.0 + 30.0 * std::sin(i * 0.9)), 1.0, 0.0, 0.0, i * 16.0);
        const auto t0 = Clock::now();
        engine.UpdateStroke(*canvas, point);
        samples.push_back(Ms(t0, Clock::now()));
        if (samples.back() > kSlowEventMs && i >= 2) {
            break;
        }
    }
    Cost cost;
    cost.dabs = engine.StrokeDabCount();
    cost.events = static_cast<int>(samples.size());
    cost.begin_ms = begin_ms;
    const auto end0 = Clock::now();
    engine.EndStroke(*canvas);
    cost.end_ms = Ms(end0, Clock::now());
    std::sort(samples.begin(), samples.end());
    cost.event_ms = samples[samples.size() / 2];
    return cost;
}

// O que falta para a placa aceitar o traço, pela mesma decisão usada pelo motor/pincelada/HUD.
std::string MissingOnGpu(const BrushParams& params, const GpuDabAccelerator& gpu) {
    const Canvas canvas(64, 64, 72.0);
    const StrokeAssessment assessment = gpu.AssessStroke(params, canvas, *canvas.ActiveLayer(), false, 0);
    if (assessment.missing == 0 && assessment.reason.empty()) {
        return "nada: ja vai pela placa";
    }
    if (assessment.missing != 0) {
        std::string names;
        for (int bit = 0; bit < kDabFeatureCount; ++bit) {
            const DabFeatures one = DabFeatures{1} << bit;
            if ((assessment.missing & one) == 0) {
                continue;
            }
            names += (names.empty() ? "" : ", ");
            names += FirstFeatureName(one);
        }
        return names;
    }
    return assessment.reason;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const int side = argc > 1 ? std::atoi(argv[1]) : kDefaultSheet;
    const int events = argc > 2 ? std::atoi(argv[2]) : kDefaultEvents;
    // Terceiro argumento "pigmento": os pincéis que aceitam mistura de cor passam a misturar por
    // pigmento (o caminho caro no processador), para medir esse caso nos presets de fábrica.
    const bool force_pigment = argc > 3 && std::string(argv[3]) == "pigmento";
    // Quarto argumento: mede só os pincéis cujo nome contém este texto.
    const char* const only = argc > 4 ? argv[4] : nullptr;
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    GpuDabAccelerator gpu;

    std::printf("Custo no processador por evento da caneta (ms, mediana), folha %d x %d cheia, ate %d eventos de 10%% do diametro\n",
                side, side, events);
    std::printf("%-22s %10s %10s %10s   %s\n", "pincel", "600 px", "1500 px", "5000 px", "falta para a placa");
    for (BrushPreset& preset : presets) {
        if (only != nullptr && preset.name.find(only) == std::string::npos) {
            continue;
        }
        if (force_pigment && SupportsColorMix(preset.params.mode)) {
            preset.params.mix_mode = ColorMixMode::Pigment;
        }
        std::printf("%-22s", preset.name.c_str());
        for (double size : kBrushSizes) {
            const Cost cost = Measure(preset.params, size, side, events);
            std::printf(" %8.1f%s", cost.event_ms, cost.events < events ? "*" : " ");
            std::fflush(stdout);
        }
        const std::string missing = MissingOnGpu(preset.params, gpu);
        std::printf("   %s\n", missing.c_str());
        if (missing.rfind("nada", 0) != 0) {
            continue;
        }
        std::printf("%-22s", "   pela placa");
        std::string edges;
        for (double size : kBrushSizes) {
            const Cost cost = Measure(preset.params, size, side, events, &gpu);
            std::printf(" %8.1f%s", cost.event_ms, cost.events < events ? "*" : " ");
            std::fflush(stdout);
            edges += std::format("  {:.0f} px: comeco {:.1f} ms, fim {:.1f} ms;", size, cost.begin_ms, cost.end_ms);
        }
        std::printf("\n   %s\n", edges.c_str());
    }
    std::printf("* = medido em menos eventos (o pincel passou de %.0f ms num evento)\n", kSlowEventMs);
    return 0;
}
