// Editor de pincel, bloco 2 — textura: deslocamento, textura presa ao carimbo, geradores procedurais
// sem costura e a receita no JSON do preset.
#include "../src/brush/brush_engine.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_texture_generators.hpp"
#include "../src/brush/brush_tile_stamper_math.hpp"
#include "../src/core/canvas/canvas.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kTex = 64;

std::shared_ptr<BrushTip> NoiseTexture() {
    return BrushTip::FromMask(kTex, kTex, GenerateProceduralTexture(TextureSource::Noise, kTex, 6, 7), "ruído");
}

void TestOffset() {
    std::cout << "[1] deslocamento: a textura e lida em (x + dx, y + dy), dando a volta\n";
    BrushParams params;
    params.texture = NoiseTexture();
    params.texture_mode = BrushTextureMode::Multiply;
    DabContext ctx;
    ctx.params = &params;
    ctx.texture_strength = 1;
    const std::vector<uint8_t>& m = params.texture->Mask();
    for (const auto& [dx, dy] : {std::pair{0, 0}, std::pair{5, 9}, std::pair{63, 1}}) {
        ctx.texture_dx = dx;
        ctx.texture_dy = dy;
        for (const auto& [x, y] : {std::pair{0, 0}, std::pair{10, 20}, std::pair{-3, 70}}) {
            const int tx = ((x + dx) % kTex + kTex) % kTex;
            const int ty = ((y + dy) % kTex + kTex) % kTex;
            const double expected = m[static_cast<size_t>(ty) * kTex + tx] / 255.0;
            assert(std::abs(ApplyTexture(ctx, x, y, 1) - expected) < 1e-12);
        }
    }
}

// Um carimbo isolado em `at`; devolve o alfa num quadrado 30×30 em volta do centro.
std::vector<uint8_t> DabAround(Vec2 at, bool per_dab) {
    Canvas canvas(256, 256, 72);
    BrushEngine engine;
    BrushParams p;
    p.size = 24;
    p.hardness = 1;
    p.texture = NoiseTexture();
    p.texture_strength = 1;
    p.texture_per_dab = per_dab;
    engine.SetParams(p);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    engine.BeginStroke(canvas, StrokePoint(at, 1.0));
    engine.EndStroke(canvas);
    std::vector<uint8_t> out;
    for (int y = -15; y < 15; ++y) {
        for (int x = -15; x < 15; ++x) {
            out.push_back(canvas.GetLayer(0)->Grid().GetPixel(static_cast<int>(at.x) + x, static_cast<int>(at.y) + y).a);
        }
    }
    return out;
}

// Diferença máxima e média entre dois carimbos.
std::pair<int, double> Diff(const std::vector<uint8_t>& p, const std::vector<uint8_t>& q) {
    int max_diff = 0;
    double sum = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        const int d = std::abs(p[i] - q[i]);
        max_diff = std::max(max_diff, d);
        sum += d;
    }
    return {max_diff, sum / static_cast<double>(p.size())};
}

void TestPerDab() {
    std::cout << "[2] textura presa ao carimbo: mesmo carimbo em lugares diferentes sai igual\n";
    const Vec2 a(60.5, 60.5);
    const Vec2 b(160.5, 101.5);   // longe e fora de fase com a textura de 64 px
    // Igual a menos do dither do canvas (depende da posição absoluta do pixel): no máximo 1 nível.
    assert(Diff(DabAround(a, true), DabAround(b, true)).first <= 1);
    // Presa ao canvas (o de antes): a textura muda com o lugar.
    assert(Diff(DabAround(a, false), DabAround(b, false)).second > 10);
}

// Salto médio entre a coluna x e a seguinte (x = n − 1: a emenda, voltando para a coluna 0).
double ColumnStep(const std::vector<uint8_t>& t, int n, int x) {
    double sum = 0;
    for (int y = 0; y < n; ++y) {
        sum += std::abs(t[static_cast<size_t>(y) * n + x] - t[static_cast<size_t>(y) * n + (x + 1) % n]);
    }
    return sum / n;
}

void TestGenerators() {
    std::cout << "[3] geradores: deterministicos, sementes diferem, sem costura\n";
    for (TextureSource s : {TextureSource::Noise, TextureSource::Paper, TextureSource::Canvas, TextureSource::Hatch,
                            TextureSource::Dots}) {
        const auto t1 = GenerateProceduralTexture(s, 128, 10, 3);
        assert(t1.size() == 128u * 128u);
        assert(t1 == GenerateProceduralTexture(s, 128, 10, 3));
        if (s != TextureSource::Hatch) {   // hachura não depende da semente
            assert(t1 != GenerateProceduralTexture(s, 128, 10, 4));
        }
        // Sem costura: o salto da última coluna para a primeira não passa do maior salto interno (a
        // emenda é só mais uma borda de célula/fio, como as de dentro).
        double worst_inner = 0;
        for (int x = 0; x < 127; ++x) {
            worst_inner = std::max(worst_inner, ColumnStep(t1, 128, x));
        }
        assert(ColumnStep(t1, 128, 127) <= worst_inner + 1);
    }
    assert(GenerateProceduralTexture(TextureSource::Noise, 64, 8, 1) !=
           GenerateProceduralTexture(TextureSource::Dots, 64, 8, 1));
    assert(GenerateProceduralTexture(TextureSource::Baked, 64, 8, 1).empty());
    assert(GenerateProceduralTexture(TextureSource::Image, 64, 8, 1).empty());
}

std::string ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void TestRecipeJson() {
    std::cout << "[4] receita no JSON: ida e volta; sem receita, nada a mais\n";
    const std::string path = "/tmp/opencode/test_texture_procedural.json";
    BrushPreset plain;
    plain.id = "sem";
    BrushPreset with;
    with.id = "com";
    with.texture_recipe.source = TextureSource::Canvas;
    with.texture_recipe.seed = 42;
    with.texture_recipe.size = 512;
    with.texture_recipe.detail = 9;
    with.texture_recipe.brightness = 0.25;
    with.texture_recipe.contrast = 1.5;
    with.texture_recipe.invert = true;
    with.texture_recipe.cutoff_policy = 2;
    with.texture_recipe.cutoff_left = 10;
    with.texture_recipe.cutoff_right = 200;
    assert(SaveBrushPresetsJson(path, {plain}));
    assert(ReadAll(path).find("texture_recipe") == std::string::npos);
    assert(SaveBrushPresetsJson(path, {plain, with}));
    std::vector<BrushPreset> back;
    assert(LoadBrushPresetsJson(path, back) && back.size() == 2);
    assert(back[0].texture_recipe == TextureRecipe{});
    assert(back[1].texture_recipe == with.texture_recipe);
    std::remove(path.c_str());
}

} // namespace

int main(int, char**) {
    TestOffset();
    TestPerDab();
    TestGenerators();
    TestRecipeJson();
    std::cout << "OK\n";
    return 0;
}
