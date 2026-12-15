// Dedo e Desfoque sobre área vazia: não criam ladrilho nem trabalham onde nada pode mudar, e o
// resultado onde HÁ o que mudar é o de sempre. Os hashes foram gravados com o motor de antes da
// mudança (2026-12-15): a otimização só pode evitar trabalho, não mudar pixel.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "canvas_pixel_hash.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace Draw;

namespace {

constexpr int kCanvas = 1024;        // 4 × 4 ladrilhos
constexpr int kContentSide = 330;    // conteúdo passa um pouco do primeiro ladrilho
constexpr double kBrushSize = 200;

// Bloco no canto de cima à esquerda, opaco no miolo e com borda de alfa irregular.
void FillContent(Canvas& canvas) {
    SparseGrid& grid = canvas.GetLayer(0)->Grid();
    for (int y = 0; y < kContentSide; ++y) {
        for (int x = 0; x < kContentSide; ++x) {
            const int edge = std::min(kContentSide - 1 - x, kContentSide - 1 - y);
            const int alpha = std::min(255, 40 + edge * 9 + ((x * 7 + y * 13) % 23));
            grid.SetPixel(x, y, Color32(static_cast<uint8_t>(30 + x % 200), static_cast<uint8_t>(90 + y % 150),
                                        200, static_cast<uint8_t>(alpha)));
        }
    }
}

struct Case {
    const char* name;
    BrushPaintMode mode;
    Vec2 from;
    Vec2 to;
    bool only_empty_area;   // o traço inteiro passa longe do conteúdo: nada pode mudar
    uint64_t expected;
};

struct Outcome {
    uint64_t hash = 0;
    size_t tiles_during_stroke = 0;   // ladrilhos da camada com o traço ainda aberto
};

Outcome RunCase(const Case& c) {
    Canvas canvas(kCanvas, kCanvas, 72);
    FillContent(canvas);
    BrushParams params;
    params.mode = c.mode;
    params.size = kBrushSize;
    params.density = 0.8;
    params.hardness = 0.6;
    BrushEngine engine;
    engine.SetStabilizerLevel(0);
    engine.SetParams(params);

    constexpr int kSteps = 6;
    Outcome outcome;
    for (int i = 0; i <= kSteps; ++i) {
        const double t = static_cast<double>(i) / kSteps;
        const StrokePoint point(Vec2(c.from.x + (c.to.x - c.from.x) * t, c.from.y + (c.to.y - c.from.y) * t),
                                1.0, 0, 0, 1 + i * 8);
        if (i == 0) {
            engine.BeginStroke(canvas, point);
        } else {
            engine.UpdateStroke(canvas, point);
        }
    }
    outcome.tiles_during_stroke = canvas.GetLayer(0)->Grid().ActiveTileCount();
    engine.EndStroke(canvas);
    outcome.hash = TestHash::HashCanvasPixels(canvas);
    return outcome;
}

} // namespace

int main(int, char**) {
    Canvas untouched(kCanvas, kCanvas, 72);
    FillContent(untouched);
    const uint64_t untouched_hash = TestHash::HashCanvasPixels(untouched);
    const size_t content_tiles = untouched.GetLayer(0)->Grid().ActiveTileCount();

    const Case cases[] = {
        {"dedo: do conteudo para o vazio", BrushPaintMode::Smudge, Vec2(150, 150), Vec2(820, 700), false, 0xaa9b9ee84328bf0bull},
        {"dedo: so no vazio", BrushPaintMode::Smudge, Vec2(620, 640), Vec2(900, 880), true, 0},
        {"desfoque: cruzando a borda do conteudo", BrushPaintMode::Blur, Vec2(200, 300), Vec2(700, 380), false, 0x14e40ca247d1f4a5ull},
        {"desfoque: so no vazio", BrushPaintMode::Blur, Vec2(620, 640), Vec2(900, 880), true, 0},
    };
    const bool print_only = std::getenv("DRAW_PRINT_GOLDEN") != nullptr;
    for (const Case& c : cases) {
        const Outcome got = RunCase(c);
        if (print_only) {
            std::cout << c.name << " = 0x" << std::hex << got.hash << std::dec << "ull  ladrilhos no traco="
                      << got.tiles_during_stroke << " (conteudo=" << content_tiles << ")\n";
            continue;
        }
        std::cout << "[area vazia] " << c.name << "\n";
        if (c.only_empty_area) {
            assert(got.hash == untouched_hash);                    // nada mudou
            assert(got.tiles_during_stroke == content_tiles);      // e nenhum ladrilho foi criado à toa
            continue;
        }
        if (got.hash != c.expected) {
            std::cerr << "hash diferente em '" << c.name << "': 0x" << std::hex << got.hash << " (esperado 0x"
                      << c.expected << ")\n";
        }
        assert(got.hash == c.expected);
    }
    std::cout << "OK\n";
    return 0;
}
