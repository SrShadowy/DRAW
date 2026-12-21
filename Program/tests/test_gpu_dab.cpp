// F64d (BETA): o carimbo do dedo com mistura pela placa de vídeo contra o do processador.
// O resultado não é igual bit a bit (ponto flutuante de 32 bits, funções exatas no lugar das
// tabelas), então a comparação é por tolerância: diferença média e máxima por canal. O que é exato:
// a placa repetida dá sempre o mesmo documento, e um pincel que o acelerador não aceita sai igual
// ao de sempre. Sem OpenGL na plataforma o teste confere só essa última parte.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/ui/brush_gpu/gpu_dab_accelerator.hpp"
#include "canvas_pixel_hash.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheet = 1536;   // 6 × 6 ladrilhos
constexpr int kStrokePoints = 24;
// Medido em 2026-12-21 (RX 9070 XT, 24 eventos): média de 0,002 a 0,007 nível por canal e máxima
// de 1 a 2 níveis nos seis pincéis. Os tetos deixam folga para outra placa e pegam conta errada
// (faixa trocada, patch deslocado, ponta girada ao contrário, ladrilho que não voltou).
constexpr double kMaxMeanDiff = 0.05;
constexpr int kMaxChannelDiff = 4;
constexpr double kCoarsePatchBrushPx = 2400;   // acima de 2048 px o patch vira blocos de 2×2

// Os seis pincéis são medidos antes de o teste decidir: a saída mostra todos, não só o primeiro.
bool g_all_close = true;

// Quadro em andamento: faixas de cor opacas, um trecho semitransparente e um canto vazio.
std::shared_ptr<Canvas> MakeSheet() {
    auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 300.0);
    Layer* layer = canvas->ActiveLayer();
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            if (tx == 0 && ty == 0) {
                continue;   // canto vazio: o dedo arrasta tinta para o transparente
            }
            Color32* data = layer->Grid().GetOrCreateTile(tx, ty)->Data();
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    const uint8_t alpha = (tx == 3) ? static_cast<uint8_t>(64 + (gy / 8) % 160) : 255;
                    data[y * Tile::SIZE + x] =
                        Color32(static_cast<uint8_t>(30 + (gx / 3) % 200), static_cast<uint8_t>(40 + (gy / 2) % 180),
                                static_cast<uint8_t>((gx / 96) % 2 ? 210 : 40), alpha);
                }
            }
        }
    }
    layer->BumpRevision();
    return canvas;
}

std::vector<uint8_t> Flatten(const Canvas& canvas) {
    std::vector<uint8_t> pixels(static_cast<size_t>(kSheet) * kSheet * 4, 0);
    const SparseGrid& grid = canvas.ActiveLayer()->Grid();
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            const Tile* tile = grid.GetTile(tx, ty);
            if (!tile) {
                continue;
            }
            for (int y = 0; y < Tile::SIZE; ++y) {
                const size_t at = (static_cast<size_t>(ty * Tile::SIZE + y) * kSheet + tx * Tile::SIZE) * 4;
                std::memcpy(pixels.data() + at, tile->Data() + y * Tile::SIZE, static_cast<size_t>(Tile::SIZE) * 4);
            }
        }
    }
    return pixels;
}

// Risco em S pela folha, com a pressão variando.
StrokePoint PointAt(int i) {
    const double t = static_cast<double>(i) / kStrokePoints;
    const double x = 200 + (kSheet - 400) * t;
    const double y = kSheet / 2 + 380 * std::sin(t * 6.2831853);
    return StrokePoint(Vec2(x, y), 0.6 + 0.4 * std::sin(t * 9.0), 0.0, 0.0, t * 400.0);
}

struct Result {
    std::vector<uint8_t> pixels;
    bool accelerated = false;
    bool resident = false;
};

// `resident`: a camada fica só na placa durante o traço e os ladrilhos recebem tudo no fim.
Result Paint(const BrushParams& params, DabAccelerator* accelerator, GpuDabAccelerator* resident = nullptr) {
    const std::shared_ptr<Canvas> canvas = MakeSheet();
    if (resident) {
        resident->PrepareResident(canvas->ActiveLayer());
    }
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(Color32(220, 60, 30, 255));
    engine.SetDabAccelerator(accelerator);
    engine.BeginStroke(*canvas, PointAt(0));
    Result result;
    result.accelerated = engine.IsStrokeAccelerated();
    result.resident = resident != nullptr && resident->IsResident();
    for (int i = 1; i <= kStrokePoints; ++i) {
        engine.UpdateStroke(*canvas, PointAt(i));
    }
    engine.EndStroke(*canvas);
    result.pixels = Flatten(*canvas);
    return result;
}

struct Diff {
    double mean = 0;
    int max = 0;
    long long touched = 0;
};

Diff Compare(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const std::vector<uint8_t>& before) {
    Diff diff;
    long long total = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
        if (std::memcmp(&a[i], &before[i], 4) == 0 && std::memcmp(&b[i], &before[i], 4) == 0) {
            continue;
        }
        ++diff.touched;
        for (int c = 0; c < 4; ++c) {
            const int delta = std::abs(a[i + c] - b[i + c]);
            diff.max = std::max(diff.max, delta);
            total += delta;
        }
    }
    diff.mean = diff.touched ? static_cast<double>(total) / (4.0 * diff.touched) : 0.0;
    return diff;
}

BrushParams OilReal(double size) {
    return DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, size);
}

// Variante do Óleo Real sem ponta nem textura, com outro espaço de mistura.
BrushParams PlainSmudge(double size, ColorMixMode mode) {
    BrushParams params = OilReal(size);
    params.custom_tip.reset();
    params.texture.reset();
    params.mix_mode = mode;
    return params;
}

bool CheckClose(const char* name, const BrushParams& params, GpuDabAccelerator& gpu,
                const std::vector<uint8_t>& before) {
    const Result by_cpu = Paint(params, nullptr);
    const Result by_gpu = Paint(params, &gpu);
    assert(!by_cpu.accelerated);
    if (!by_gpu.accelerated) {
        std::cout << "  " << name << ": a placa recusou o traco (sem OpenGL?): comparacao pulada\n";
        return false;
    }
    const Result again = Paint(params, &gpu);
    assert(again.pixels == by_gpu.pixels);   // a placa repetida dá o mesmo documento
    // Camada residente: os mesmos programas, só a hora de devolver os pixels muda. O documento tem
    // de ser idêntico ao do traço que devolve a cada passo.
    const Result kept = Paint(params, &gpu, &gpu);
    assert(kept.accelerated && kept.resident);
    assert(kept.pixels == by_gpu.pixels);
    const Diff diff = Compare(by_cpu.pixels, by_gpu.pixels, before);
    std::cout << "  " << name << ": " << diff.touched << " pixels tocados, diferenca media " << diff.mean
              << ", maxima " << diff.max << "\n";
    g_all_close = g_all_close && diff.touched > 0 && diff.mean < kMaxMeanDiff && diff.max <= kMaxChannelDiff;
    return true;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    GpuDabAccelerator gpu;
    const std::vector<uint8_t> before = Flatten(*MakeSheet());

    // Pincel que o acelerador não aceita (modo Cor): o motor nem tenta, e o documento é o de sempre.
    BrushParams pen = DrawTest::HeavyStroke::PresetAt("builtin_pen", 60);
    const Result pen_plain = Paint(pen, nullptr);
    const Result pen_offered = Paint(pen, &gpu);
    assert(!pen_offered.accelerated);
    assert(pen_offered.pixels == pen_plain.pixels);
    std::cout << "Teste 1: pincel fora do acelerador sai igual ao de sempre. OK\n";

    bool ran = CheckClose("Oleo Real 120 px (ponta e textura)", OilReal(120), gpu, before);
    if (ran) {
        CheckClose("Oleo Real 420 px (ponta e textura)", OilReal(420), gpu, before);
        CheckClose("pigmento 300 px, ponta redonda", PlainSmudge(300, ColorMixMode::Pigment), gpu, before);
        CheckClose("perceptual 300 px, ponta redonda", PlainSmudge(300, ColorMixMode::Perceptual), gpu, before);
        CheckClose("regular com tinta 300 px", PlainSmudge(300, ColorMixMode::Regular), gpu, before);
        CheckClose("Oleo Real 2400 px (patch em blocos, maior que a folha)", OilReal(kCoarsePatchBrushPx), gpu, before);
        assert(g_all_close);
        std::cout << "Teste 2: carimbo pela placa perto do processador em 6 pinceis. OK\n";
    }
    std::cout << "GpuDab: OK\n";
    return 0;
}
