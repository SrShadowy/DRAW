// Editor de pincel, bloco 7 — Fita: a imagem da ponta dobrada ao longo do traço (renda, galão).
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/core/canvas/canvas.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSide = 400;
constexpr double kY = 100;
constexpr double kWidth = 16;

// Tira 32×8: metade esquerda cheia, metade direita vazia (repete a cada largura × 4 = 64 px).
std::shared_ptr<BrushTip> HalfStrip() {
    std::vector<uint8_t> mask(32 * 8, 0);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 16; ++x) {
            mask[static_cast<size_t>(y) * 32 + x] = 255;
        }
    }
    return BrushTip::FromMask(32, 8, mask, "meia");
}

BrushParams Ribbon(double density = 1) {
    BrushParams p;
    p.mode = BrushPaintMode::Color;
    p.size = kWidth;
    p.density = density;
    p.ribbon = true;
    p.custom_tip = HalfStrip();
    return p;
}

void Draw(Canvas& canvas, BrushEngine& engine, const std::vector<Vec2>& path, Color32 color = Color32(0, 0, 0, 255)) {
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(path.front(), 1.0, 0, 0, 1));
    for (size_t i = 1; i < path.size(); ++i) {
        engine.UpdateStroke(canvas, StrokePoint(path[i], 1.0, 0, 0, 1 + static_cast<double>(i)));
    }
    engine.EndStroke(canvas);
}

std::vector<Vec2> Line(Vec2 a, Vec2 b, int n) {
    std::vector<Vec2> out;
    for (int i = 0; i <= n; ++i) {
        out.push_back(a + (b - a) * (static_cast<double>(i) / n));
    }
    return out;
}

uint8_t AlphaAt(const Canvas& canvas, int x, int y) {
    return canvas.GetLayer(0)->Grid().GetPixel(x, y).a;
}

uint64_t Hash(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            const Color32 c = canvas.GetLayer(0)->Grid().GetPixel(x, y);
            h = (h ^ ((uint32_t(c.r) << 24) | (uint32_t(c.g) << 16) | (uint32_t(c.b) << 8) | c.a)) * 1099511628211ull;
        }
    }
    return h;
}

void TestRepeatAlongStroke() {
    std::cout << "[1] a tira repete ao longo do traco (U = comprimento percorrido)\n";
    Canvas canvas(kSide, kSide, 72);
    BrushEngine engine;
    engine.SetParams(Ribbon());
    Draw(canvas, engine, Line(Vec2(20, kY), Vec2(340, kY), 80));
    for (int a = 0; a < 256; a += 4) {
        const int phase = a % 64;
        if (phase < 3 || (phase > 29 && phase < 35) || phase > 61) {
            continue;   // perto das bordas da metade cheia (interpolação)
        }
        const bool inked = AlphaAt(canvas, 20 + a, static_cast<int>(kY)) > 200;
        assert(inked == (phase < 32));
    }
    // Largura: fora da meia largura (8 px) não pinta.
    assert(AlphaAt(canvas, 30, static_cast<int>(kY) + 10) == 0 && AlphaAt(canvas, 30, static_cast<int>(kY) + 6) > 0);
    // Ponta reta no começo: nada antes do primeiro ponto.
    assert(AlphaAt(canvas, 17, static_cast<int>(kY)) == 0);
}

void TestFoldDoesNotDarken() {
    std::cout << "[2] ida e volta no mesmo lugar nao escurece (cobertura maxima)\n";
    BrushParams plain = Ribbon(0.5);
    plain.custom_tip = nullptr;   // fita lisa
    Canvas once(kSide, kSide, 72);
    BrushEngine e1;
    e1.SetParams(plain);
    Draw(once, e1, Line(Vec2(20, kY), Vec2(300, kY), 70));
    Canvas back_and_forth(kSide, kSide, 72);
    BrushEngine e2;
    e2.SetParams(plain);
    std::vector<Vec2> path = Line(Vec2(20, kY), Vec2(300, kY), 70);
    const std::vector<Vec2> back = Line(Vec2(300, kY), Vec2(60, kY), 60);
    path.insert(path.end(), back.begin() + 1, back.end());
    Draw(back_and_forth, e2, path);
    const uint8_t single = AlphaAt(once, 150, static_cast<int>(kY));
    assert(single > 100 && single < 160);   // ~50%
    assert(AlphaAt(back_and_forth, 150, static_cast<int>(kY)) == single);
}

void TestUndoAndDeterminism() {
    std::cout << "[3] desfazer pelos tiles antigos; mesmo traco = mesmos pixels\n";
    Canvas canvas(kSide, kSide, 72);
    const uint64_t blank = Hash(canvas);
    BrushEngine engine;
    engine.SetParams(Ribbon());
    std::vector<Vec2> curve;
    for (int i = 0; i <= 90; ++i) {
        curve.emplace_back(40 + i * 3.0, 200 + 60 * std::sin(i * 0.08));
    }
    Draw(canvas, engine, curve);
    const uint64_t drawn = Hash(canvas);
    assert(drawn != blank);
    for (const auto& [key, tile] : engine.StrokeOldTiles()) {
        SparseGrid& grid = canvas.GetLayer(0)->Grid();
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (tile) {
            *grid.GetOrCreateTile(tx, ty) = *tile;
        } else {
            grid.RemoveTile(tx, ty);
        }
    }
    assert(Hash(canvas) == blank);

    Canvas again(kSide, kSide, 72);
    BrushEngine e2;
    e2.SetParams(Ribbon());
    Draw(again, e2, curve);
    assert(Hash(again) == drawn);
}

void TestEraserAndOff() {
    std::cout << "[4] borracha em fita; desligada = carimbos de antes\n";
    Canvas canvas(kSide, kSide, 72);
    BrushEngine painter;
    BrushParams solid = Ribbon();
    solid.custom_tip = nullptr;
    solid.size = 60;
    painter.SetParams(solid);
    Draw(canvas, painter, Line(Vec2(20, kY), Vec2(340, kY), 80));
    BrushEngine eraser;
    BrushParams erase = Ribbon();
    erase.mode = BrushPaintMode::Eraser;
    eraser.SetParams(erase);
    Draw(canvas, eraser, Line(Vec2(20, kY), Vec2(340, kY), 80));
    assert(AlphaAt(canvas, 20 + 10, static_cast<int>(kY)) == 0);    // metade cheia da tira apagou
    assert(AlphaAt(canvas, 20 + 45, static_cast<int>(kY)) == 255);  // metade vazia não

    BrushParams off = Ribbon();
    off.ribbon = false;
    assert(!UsesRibbon(off) && !UsesRibbon(BrushParams{}));
    BrushParams smudge = Ribbon();
    smudge.mode = BrushPaintMode::Smudge;
    assert(!UsesRibbon(smudge));
}

} // namespace

int main(int, char**) {
    TestRepeatAlongStroke();
    TestFoldDoesNotDarken();
    TestUndoAndDeterminism();
    TestEraserAndOff();
    std::cout << "OK\n";
    return 0;
}
