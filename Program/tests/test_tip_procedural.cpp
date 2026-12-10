// Editor de pincel, bloco 3 — ponta procedural: forma, proporção, dureza, pontas, densidade,
// aleatoriedade, quadros e a receita no JSON do preset.
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip_generators.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kN = 128;

TipRecipe Base() {
    TipRecipe r;
    r.source = TipSource::Procedural;
    r.size = kN;
    return r;
}

// Valor no ponto em coordenadas normalizadas [-1, 1] (pixel mais próximo).
int At(const std::vector<uint8_t>& m, double nx, double ny) {
    const int x = std::clamp(static_cast<int>((nx + 1) / 2 * kN), 0, kN - 1);
    const int y = std::clamp(static_cast<int>((ny + 1) / 2 * kN), 0, kN - 1);
    return m[static_cast<size_t>(y) * kN + x];
}

int Polar(const std::vector<uint8_t>& m, double radius, double deg) {
    const double a = deg * std::numbers::pi / 180;
    return At(m, radius * std::cos(a), radius * std::sin(a));
}

void TestShapes() {
    std::cout << "[1] circulo, proporcao, retangulo, dureza\n";
    const auto circle = GenerateProceduralTip(Base());
    assert(circle.size() == static_cast<size_t>(kN) * kN);
    assert(At(circle, 0, 0) == 255 && At(circle, 0.95, 0.95) == 0 && Polar(circle, 0.9, 45) == 255);

    TipRecipe flat = Base();
    flat.ratio = 0.5;
    const auto squashed = GenerateProceduralTip(flat);
    assert(At(squashed, 0.75, 0) == 255 && At(squashed, 0, 0.75) == 0);

    TipRecipe rect = Base();
    rect.shape = TipShape::Rectangle;
    assert(At(GenerateProceduralTip(rect), 0.9, 0.9) == 255);

    TipRecipe soft = Base();
    soft.hardness_h = 0;
    soft.hardness_v = 0;
    const auto s = GenerateProceduralTip(soft);
    assert(std::abs(Polar(s, 0.5, 30) - 127) <= 6);   // queda linear: metade no meio do raio
    assert(At(s, 0, 0) >= 250);
}

void TestSpikes() {
    std::cout << "[2] pontas: petala no eixo, vazio entre petalas\n";
    TipRecipe star = Base();
    star.spikes = 5;
    star.ratio = 0.3;
    const auto m = GenerateProceduralTip(star);
    for (int k = 0; k < 5; ++k) {
        assert(Polar(m, 0.8, k * 72.0) == 255);         // eixo de cada pétala
        assert(Polar(m, 0.8, k * 72.0 + 36) == 0);      // entre duas pétalas
    }
}

void TestDensityRandomFrames() {
    std::cout << "[3] densidade, aleatoriedade, quadros pela semente\n";
    TipRecipe sparse = Base();
    sparse.density = 0.5;
    const auto m = GenerateProceduralTip(sparse);
    int inside = 0;
    int inked = 0;
    for (int y = 0; y < kN; ++y) {
        for (int x = 0; x < kN; ++x) {
            const double nx = (x + 0.5) * 2 / kN - 1;
            const double ny = (y + 0.5) * 2 / kN - 1;
            if (std::hypot(nx, ny) < 0.9) {
                ++inside;
                inked += m[static_cast<size_t>(y) * kN + x] > 0 ? 1 : 0;
            }
        }
    }
    const double fraction = static_cast<double>(inked) / inside;
    assert(fraction > 0.45 && fraction < 0.55);
    assert(GenerateProceduralTip(sparse, 0) == GenerateProceduralTip(sparse, 0));   // determinística
    assert(GenerateProceduralTip(sparse, 0) != GenerateProceduralTip(sparse, 1));   // outro quadro, outra semente

    TipRecipe rough = Base();
    rough.randomness = 1;
    const auto r = GenerateProceduralTip(rough);
    assert(r != GenerateProceduralTip(Base()));
    // Sem aleatoriedade nem densidade, os quadros são iguais (a semente não muda nada).
    assert(GenerateProceduralTip(Base(), 0) == GenerateProceduralTip(Base(), 3));

    TipRecipe baked;
    assert(GenerateProceduralTip(baked).empty());
}

std::string ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void TestRecipeJson() {
    std::cout << "[4] receita da ponta no JSON: ida e volta; sem receita, nada a mais\n";
    const std::string path = "/tmp/opencode/test_tip_procedural.json";
    BrushPreset plain;
    plain.id = "sem";
    BrushPreset with;
    with.id = "com";
    with.tip_recipe = Base();
    with.tip_recipe.shape = TipShape::Rectangle;
    with.tip_recipe.ratio = 0.25;
    with.tip_recipe.hardness_h = 0.5;
    with.tip_recipe.hardness_v = 0.75;
    with.tip_recipe.spikes = 6;
    with.tip_recipe.randomness = 0.125;
    with.tip_recipe.density = 0.375;
    with.tip_recipe.seed = 77;
    with.tip_recipe.frames = 4;
    assert(SaveBrushPresetsJson(path, {plain}));
    assert(ReadAll(path).find("tip_recipe") == std::string::npos);
    assert(SaveBrushPresetsJson(path, {plain, with}));
    std::vector<BrushPreset> back;
    assert(LoadBrushPresetsJson(path, back) && back.size() == 2);
    assert(back[0].tip_recipe == TipRecipe{});
    assert(back[1].tip_recipe == with.tip_recipe);
    std::remove(path.c_str());
}

} // namespace

int main(int, char**) {
    TestShapes();
    TestSpikes();
    TestDensityRandomFrames();
    TestRecipeJson();
    std::cout << "OK\n";
    return 0;
}
