// Carimbo grande do modo Cor sobre conteúdo variado (cor chapada, ruído, transparente, degradê de
// alfa): o resultado é fixado por hash. Protege os laços por pixel do miolo (ladrilhos inteiros
// dentro do carimbo) e da borda esfumada: qualquer otimização ali tem de manter os mesmos bytes.
// Os valores foram gravados com o motor de antes da otimização do pincel gigante (2026-12-13).
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kCanvas = 1024;          // 4 × 4 ladrilhos
constexpr int kHalf = kCanvas / 2;
constexpr double kBrushSize = 900;     // miolo cobre ladrilhos inteiros; a borda esfumada, os de fora
const Color32 kInk(230, 40, 40, 255);

// Gerador fixo para o ruído (não depende de plataforma).
uint32_t NextNoise(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

// Quadrantes: cor chapada opaca, ruído com alfa variado (inclui 0), vazio e degradê de alfa.
void FillContent(Canvas& canvas) {
    SparseGrid& grid = canvas.GetLayer(0)->Grid();
    uint32_t noise = 12345u;
    for (int y = 0; y < kCanvas; ++y) {
        for (int x = 0; x < kCanvas; ++x) {
            if (x < kHalf && y < kHalf) {
                grid.SetPixel(x, y, Color32(40, 110, 200, 255));
            } else if (x >= kHalf && y < kHalf) {
                const uint32_t n = NextNoise(noise);
                grid.SetPixel(x, y, Color32(n & 0xFF, (n >> 8) & 0xFF, (n >> 16) & 0xFF,
                                            (NextNoise(noise) & 3) == 0 ? 0 : (NextNoise(noise) & 0xFF)));
            } else if (x >= kHalf && y >= kHalf) {
                grid.SetPixel(x, y, Color32(20, 180, 90, static_cast<uint8_t>((x - kHalf) / 2)));
            }
        }
    }
}

struct Case {
    const char* name;
    double density;
    double hardness;
    bool lock_alpha;
    bool with_selection;
    double pressure;
    uint64_t expected;
};

uint64_t RunCase(const Case& c) {
    Canvas canvas(kCanvas, kCanvas, 72);
    FillContent(canvas);
    canvas.GetLayer(0)->SetLockTransparency(c.lock_alpha);
    if (c.with_selection) {
        canvas.GetSelection().SelectRect(RectI(100, 150, 900, 800));
    }
    BrushParams params;
    params.mode = BrushPaintMode::Color;
    params.size = kBrushSize;
    params.density = c.density;
    params.hardness = c.hardness;
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(kInk);
    engine.BeginStroke(canvas, StrokePoint(Vec2(380, 420), c.pressure, 0, 0, 1));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(520, 500), c.pressure, 0, 0, 9));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(660, 610), c.pressure * 0.8, 0, 0, 17));
    engine.EndStroke(canvas);
    return TestHash::HashCanvasPixels(canvas);
}

} // namespace

int main(int, char**) {
    const Case cases[] = {
        {"macio, densidade 0,6", 0.6, 0.8, false, false, 1.0, 0x1d16201b203c2826ull},
        {"duro e opaco", 1.0, 1.0, false, false, 1.0, 0x2ab4dba79d5103f3ull},
        {"transparencia travada", 0.5, 0.8, true, false, 1.0, 0x9cdfe947f9559c9bull},
        {"com selecao", 0.6, 0.8, false, true, 1.0, 0x30ed87f788e049a2ull},
        {"pressao leve (alfa baixo)", 0.2, 0.9, false, false, 0.3, 0xd0d8b242a7ca6335ull},
        {"macio, quase opaco", 0.97, 0.5, false, false, 1.0, 0x337189ece083171aull},
    };
    const bool print_only = std::getenv("DRAW_PRINT_GOLDEN") != nullptr;
    for (const Case& c : cases) {
        const uint64_t got = RunCase(c);
        if (print_only) {
            std::cout << c.name << " = 0x" << std::hex << got << std::dec << "ull\n";
            continue;
        }
        std::cout << "[carimbo grande] " << c.name << "\n";
        if (got != c.expected) {
            std::cerr << "hash diferente em '" << c.name << "': 0x" << std::hex << got << " (esperado 0x"
                      << c.expected << ")\n";
        }
        assert(got == c.expected);
    }
    std::cout << "OK\n";
    return 0;
}
