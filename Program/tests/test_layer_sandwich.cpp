// docs/GPU.md §3.1: a pilha de camadas separada em "abaixo ⊕ camada ⊕ acima" (render/layer_sandwich),
// que é o que deixa a camada riscada pela placa aparecer na tela sem recompor tudo. O teste confere
// quando a separação vale, o motivo quando não vale, e que as três partes juntas dão a mesma imagem
// que o compositor de sempre (com folga de arredondamento: o compositor arredonda a cada camada).
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/layer_sandwich.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheet = 256;   // um ladrilho
// O compositor arredonda para 8 bits depois de cada camada; juntar as partes em ponto flutuante
// arredonda uma vez só. Três camadas de cada lado dão no máximo 3 níveis de diferença.
constexpr int kMaxChannelDiff = 3;

void Fill(Layer& layer, int seed, uint8_t alpha_base) {
    Color32* data = layer.Grid().GetOrCreateTile(0, 0)->Data();
    for (int y = 0; y < Tile::SIZE; ++y) {
        for (int x = 0; x < Tile::SIZE; ++x) {
            data[y * Tile::SIZE + x] =
                Color32(static_cast<uint8_t>((x * 3 + seed * 40) & 0xFF), static_cast<uint8_t>((y * 2 + seed * 70) & 0xFF),
                        static_cast<uint8_t>((x + y + seed * 90) & 0xFF),
                        static_cast<uint8_t>(alpha_base == 255 ? 255 : (alpha_base + (x + y * seed) % 100)));
        }
    }
    layer.BumpRevision();
}

// Pilha: fundo opaco, uma de multiplicar, a do meio, e duas normais por cima (uma semitransparente).
struct Stack {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(kSheet, kSheet, 72.0);
    Layer* multiply = nullptr;
    Layer* middle = nullptr;
    Layer* above_a = nullptr;
    Layer* above_b = nullptr;

    Stack() {
        Fill(*canvas->GetLayer(0), 1, 255);
        multiply = canvas->AddLayer("multiplicar").get();
        Fill(*multiply, 2, 60);
        multiply->SetBlendMode(BlendMode::Multiply);
        middle = canvas->AddLayer("meio").get();
        Fill(*middle, 3, 40);
        middle->SetOpacity(0.8f);
        above_a = canvas->AddLayer("acima a").get();
        Fill(*above_a, 4, 20);
        above_a->SetOpacity(0.6f);
        above_b = canvas->AddLayer("acima b").get();
        Fill(*above_b, 5, 10);
    }
};

struct Rgba {
    double r = 0, g = 0, b = 0, a = 0;   // pré-multiplicado, 0..1
};

Rgba Premultiplied(Color32 c, double opacity = 1.0) {
    const double a = c.a / 255.0 * opacity;
    return {c.r / 255.0 * a, c.g / 255.0 * a, c.b / 255.0 * a, a};
}

Rgba Over(Rgba top, Rgba bottom) {
    const double k = 1.0 - top.a;
    return {top.r + bottom.r * k, top.g + bottom.g * k, top.b + bottom.b * k, top.a + bottom.a * k};
}

// Teste 1: as três partes juntas contra o compositor inteiro.
void TestPartsMatchTheCompositor() {
    Stack stack;
    const LayerSandwich sandwich = ResolveLayerSandwich(*stack.canvas, *stack.middle);
    assert(sandwich.valid && std::string(sandwich.why_not).empty());
    assert(sandwich.has_below && sandwich.has_above);
    assert(std::abs(sandwich.layer_opacity - 0.8f) < 1e-6f);

    std::vector<TileRef> refs;
    std::vector<Color32> below(Tile::PIXEL_COUNT);
    std::vector<Color32> above(Tile::PIXEL_COUNT);
    std::vector<Color32> whole(Tile::PIXEL_COUNT);
    const bool below_has = ComposeSandwichBelow(*stack.canvas, sandwich, 0, 0, refs, below.data());
    const bool above_has = ComposeSandwichAbove(*stack.canvas, sandwich, 0, 0, refs, above.data());
    assert(below_has && above_has);
    const LayerFilter everything = [](const Layer&) { return true; };
    const bool whole_has = Renderer::ComposeTileStraight(*stack.canvas, 0, 0, everything, refs, whole.data());
    assert(whole_has);

    const Color32* middle = stack.middle->Grid().GetTile(0, 0)->Data();
    int max_diff = 0;
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        const Rgba joined = Over(Premultiplied(above[i]), Over(Premultiplied(middle[i], sandwich.layer_opacity),
                                                               Premultiplied(below[i])));
        const Rgba expected = Premultiplied(whole[i]);
        for (const double delta : {joined.r - expected.r, joined.g - expected.g, joined.b - expected.b,
                                   joined.a - expected.a}) {
            max_diff = std::max(max_diff, static_cast<int>(std::lround(std::abs(delta) * 255.0)));
        }
    }
    std::cout << "  diferenca maxima das tres partes contra o compositor: " << max_diff << " niveis\n";
    assert(max_diff <= kMaxChannelDiff);
    std::cout << "Teste 1: abaixo + camada + acima dao a imagem do compositor. OK\n";
}

std::string WhyNot(const Stack& stack, const Layer& layer) {
    const LayerSandwich sandwich = ResolveLayerSandwich(*stack.canvas, layer);
    assert(sandwich.valid == std::string(sandwich.why_not).empty());
    return sandwich.why_not;
}

// Teste 2: cada coisa que quebra a separação tem o seu motivo; o resto não atrapalha.
void TestWhenItDoesNotApply() {
    {
        Stack stack;   // modo de mesclagem ABAIXO não atrapalha: o de baixo é composto como sempre
        assert(WhyNot(stack, *stack.middle).empty());
        const LayerSandwich bottom = ResolveLayerSandwich(*stack.canvas, *stack.canvas->GetLayer(0));
        // Acima do fundo: multiplicar (um passo) e três normais seguidas (outro).
        assert(bottom.valid && !bottom.simple && bottom.above.size() == 2);
        assert(bottom.above[0].mode == BlendMode::Multiply && bottom.above[1].layers.size() == 3);
        const LayerSandwich top = ResolveLayerSandwich(*stack.canvas, *stack.above_b);
        assert(top.valid && top.has_below && !top.has_above);
    }
    // Cada uma destas tira a pilha do caso simples, mas ela continua se separando.
    const auto splits = [](const Stack& stack) {
        const LayerSandwich sandwich = ResolveLayerSandwich(*stack.canvas, *stack.middle);
        assert(sandwich.valid);
        return !sandwich.simple;
    };
    {
        Stack stack;
        assert(!splits(stack));
        stack.middle->SetBlendMode(BlendMode::Screen);
        assert(splits(stack));
        stack.middle->SetBlendMode(BlendMode::Normal);
        stack.middle->EnableMask(true);
        assert(splits(stack));
        stack.middle->SetMaskActive(false);   // desativada, não conta
        assert(!splits(stack));
        stack.middle->SetClippingGroup(true);
        assert(splits(stack));
        stack.middle->SetClippingGroup(false);
        stack.middle->SetLayerColorEnabled(true);
        assert(splits(stack));
        stack.middle->SetLayerColorEnabled(false);
        stack.above_a->SetBlendMode(BlendMode::Multiply);
        assert(splits(stack));
        stack.above_a->SetVisible(false);   // escondida, deixa de contar
        assert(!splits(stack));
    }
    {
        Stack stack;
        stack.above_a->SetClippingGroup(true);   // recortada pela do meio: usa o alfa dela
        const LayerSandwich sandwich = ResolveLayerSandwich(*stack.canvas, *stack.middle);
        assert(sandwich.valid && !sandwich.simple && sandwich.above.size() == 2);
        assert(sandwich.above[0].clipped_to_layer && !sandwich.above[1].clipped_to_layer);
        stack.above_a->SetBlendMode(BlendMode::BinaryThreshold);
        assert(WhyNot(stack, *stack.middle).empty());   // o limiar é decidido antes do recorte
        // A mesma camada recortada não atrapalha quem está mais abaixo da base dela.
        assert(WhyNot(stack, *stack.multiply).empty());
    }
    {
        Stack stack;   // cada modo de mesclagem acima é uma textura: há um teto
        for (size_t i = 0; i <= kMaxSandwichSteps; ++i) {
            assert(WhyNot(stack, *stack.middle).empty() == (i < kMaxSandwichSteps));
            stack.canvas->AddLayer("modo")->SetBlendMode(BlendMode::Multiply);
        }
    }
    {
        Stack stack;
        BorderEffect border;
        border.SetEnabled(true);
        stack.middle->SetBorder(border);
        assert(WhyNot(stack, *stack.middle) == "camada com contorno");
    }
    {
        Stack stack;
        stack.middle->SetVisible(false);
        assert(WhyNot(stack, *stack.middle) == "a camada está oculta");
        stack.middle->SetVisible(true);
        Layer* folder = stack.canvas->AddFolder("pasta").get();
        stack.middle->SetParentFolderId(folder->Id());
        folder->SetVisible(false);
        assert(WhyNot(stack, *stack.middle) == "a camada está oculta");
        folder->SetVisible(true);
        assert(WhyNot(stack, *stack.middle).empty());
        stack.middle->SetOpacity(0.0f);
        assert(WhyNot(stack, *stack.middle) == "camada com opacidade zero");
    }
    {
        Stack stack;   // sozinha no documento: nada abaixo, nada acima
        const auto alone = std::make_shared<Canvas>(kSheet, kSheet, 72.0);
        const LayerSandwich only = ResolveLayerSandwich(*alone, *alone->GetLayer(0));
        assert(only.valid && !only.has_below && !only.has_above);
        assert(!ResolveLayerSandwich(*alone, *stack.middle).valid);   // camada de outro documento
    }
    std::cout << "Teste 2: cada caso que nao se separa tem o seu motivo. OK\n";
}

// Teste 3: a base do recorte é uma pasta que tem, por cima, outro recorte dentro dela. O conjunto de
// dentro não é o desta camada: a pasta entra inteira (sumia o que ficava embaixo dele, só ao riscar).
void TestFolderBaseWithClippedInside() {
    Canvas canvas(kSheet, kSheet, 72.0);
    Layer* skin = canvas.AddLayer("pele").get();
    Fill(*skin, 1, 255);
    Layer* shirt = canvas.AddLayer("camisa").get();
    Fill(*shirt, 2, 60);
    Layer* shade = canvas.AddLayer("sombra da camisa").get();
    Fill(*shade, 3, 40);
    shade->SetClippingGroup(true);
    Layer* folder = canvas.AddFolder("pasta").get();
    for (Layer* inside : {skin, shirt, shade}) {
        inside->SetParentFolderId(folder->Id());
    }
    std::vector<TileRef> refs;
    std::vector<Color32> whole(Tile::PIXEL_COUNT);
    const LayerFilter everything = [](const Layer&) { return true; };
    [[maybe_unused]] const bool whole_has =
        Renderer::ComposeTileStraight(canvas, 0, 0, everything, refs, whole.data());
    assert(whole_has);

    const auto base_matches = [&](const Layer& layer) {
        const LayerSandwich sandwich = ResolveLayerSandwich(canvas, layer);
        assert(sandwich.valid && sandwich.in_clip_group);
        std::vector<Color32> base(Tile::PIXEL_COUNT);
        const bool has_base = ComposeSandwichClipBase(canvas, sandwich, 0, 0, refs, base.data());
        return has_base && std::equal(whole.begin(), whole.end(), base.begin());
    };
    Layer* first = canvas.AddLayer("sombra da pasta").get();   // ainda vazias: a base é a folha toda
    first->SetClippingGroup(true);
    assert(base_matches(*first));
    Layer* second = canvas.AddLayer("luz da pasta").get();
    second->SetClippingGroup(true);
    assert(base_matches(*second));
    std::cout << "Teste 3: pasta com recorte dentro serve de base inteira. OK\n";
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestPartsMatchTheCompositor();
    TestWhenItDoesNotApply();
    TestFolderBaseWithClippedInside();
    std::cout << "LayerSandwich: OK\n";
    return 0;
}
