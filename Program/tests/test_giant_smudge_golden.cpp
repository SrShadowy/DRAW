// Dedo, óleo e pincel que carrega tinta em tamanho gigante (o patch de tinta da ponta passa de 2048 px
// e vira uma grade de blocos) sobre folhas MENORES que o patch: a maior parte do que a ponta "lê" está
// fora da folha, onde vale a borda repetida. O resultado é fixado por hash: a absorção do patch pode
// pular o que está fora da folha, desde que os bytes fiquem os mesmos. Valores gravados com o motor
// de antes dessa otimização (2026-12-18).
#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

const Color32 kInk(230, 40, 40, 255);

uint32_t NextNoise(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

// Faixas de cor chapada, ruído com alfa variado (inclui 0), vazio e degradê de alfa, até a borda da
// folha: é a borda que se repete para fora.
void FillContent(Canvas& canvas) {
    SparseGrid& grid = canvas.GetLayer(0)->Grid();
    uint32_t noise = 4321u;
    const int w = canvas.Width();
    const int h = canvas.Height();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int band = (x * 4) / w;
            if (band == 0) {
                grid.SetPixel(x, y, Color32(40, 110, 200, 255));
            } else if (band == 1) {
                const uint32_t n = NextNoise(noise);
                grid.SetPixel(x, y, Color32(n & 0xFF, (n >> 8) & 0xFF, (n >> 16) & 0xFF,
                                            (NextNoise(noise) & 3) == 0 ? 0 : (NextNoise(noise) & 0xFF)));
            } else if (band == 3) {
                grid.SetPixel(x, y, Color32(250, 210, 30, static_cast<uint8_t>((y * 255) / h)));
            }
        }
    }
}

BrushParams Preset(const std::string& id) {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == id) {
            return preset.params;
        }
    }
    assert(false);
    return {};
}

BrushParams PlainFinger() {
    BrushParams params;
    params.mode = BrushPaintMode::Smudge;
    return params;
}

struct Case {
    const char* name;
    BrushParams params;
    double size;
    int width;
    int height;
    Vec2 from;
    Vec2 to;
    uint64_t expected;
};

uint64_t RunCase(const Case& c) {
    Canvas canvas(c.width, c.height, 72);
    FillContent(canvas);
    BrushParams params = c.params;
    params.size = c.size;
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);
    engine.SetActiveColor(kInk);
    constexpr int kEvents = 3;
    for (int i = 0; i <= kEvents; ++i) {
        const StrokePoint point(c.from + (c.to - c.from) * (static_cast<double>(i) / kEvents), 0.9, 0, 0, 1 + i * 8.0);
        if (i == 0) {
            engine.BeginStroke(canvas, point);
        } else {
            engine.UpdateStroke(canvas, point);
        }
    }
    engine.EndStroke(canvas);
    return TestHash::HashCanvasPixels(canvas);
}

} // namespace

int main(int, char**) {
    const Case cases[] = {
        {"oleo real 5000 px, folha 700x500", Preset("builtin_oil_pigment"), 5000, 700, 500, Vec2(120, 90),
         Vec2(560, 410), 0xae29e8e56fe9bceull},
        {"oleo real 1600 px, folha larga 3000x400", Preset("builtin_oil_pigment"), 1600, 3000, 400, Vec2(300, 60),
         Vec2(2700, 340), 0x5916416d254cad6eull},
        {"borrao de oleo 3000 px, saindo da folha", Preset("builtin_oil_smudge"), 3000, 1200, 300, Vec2(-80, 150),
         Vec2(1260, 220), 0x29225597f8c659edull},
        {"pincel de tinta 2600 px, folha 800x600", Preset("builtin_ink_brush"), 2600, 800, 600, Vec2(700, 80),
         Vec2(90, 520), 0x3f3711e61bceddf7ull},
        {"dedo comum 2400 px, folha 900x700", PlainFinger(), 2400, 900, 700, Vec2(100, 600), Vec2(820, 120), 0x9d257df20e86d032ull},
        {"dedo comum 2400 px, folha alta 300x2600", PlainFinger(), 2400, 300, 2600, Vec2(150, 200), Vec2(160, 2400),
         0xc301e07f6aba89eaull},
    };
    const bool print_only = std::getenv("DRAW_PRINT_GOLDEN") != nullptr;
    for (const Case& c : cases) {
        const uint64_t got = RunCase(c);
        if (print_only) {
            std::cout << c.name << " = 0x" << std::hex << got << std::dec << "ull\n";
            continue;
        }
        std::cout << "[dedo gigante] " << c.name << "\n";
        if (got != c.expected) {
            std::cerr << "hash diferente em '" << c.name << "': 0x" << std::hex << got << " (esperado 0x"
                      << c.expected << ")\n";
        }
        assert(got == c.expected);
    }
    std::cout << "OK\n";
    return 0;
}
