// Camada recortada com uma pasta logo abaixo: a base é o conjunto da pasta, não uma camada só dela.
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/layer_sandwich.hpp"
#include "../src/render/renderer.hpp"

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSide = 64;
const Color32 kPaper(200, 200, 200, 255);
const Color32 kRed(220, 30, 30, 255);
const Color32 kBlue(30, 60, 220, 255);
const Color32 kShade(10, 10, 10, 255);

void Fill(Layer& layer, Color32 color, int x0, int x1) {
    for (int y = 0; y < kSide; ++y) {
        for (int x = x0; x < x1; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
    layer.BumpRevision();
}

// Fundo; pasta com "a" [0,20) e "b" [30,50); e a sombra recortada, cheia, por cima da pasta.
struct Doc {
    Canvas canvas{kSide, kSide, 300.0};
    Layer* paper = canvas.GetLayer(0);
    Layer* a = canvas.AddLayer("a").get();
    Layer* b = canvas.AddLayer("b").get();
    Layer* folder = canvas.AddFolder("Pasta").get();
    Layer* shade = canvas.AddLayer("sombra").get();

    Doc() {
        a->SetParentFolderId(folder->Id());
        b->SetParentFolderId(folder->Id());
        Fill(*paper, kPaper, 0, kSide);
        Fill(*a, kRed, 0, 20);
        Fill(*b, kBlue, 30, 50);
        Fill(*shade, kShade, 0, kSide);
        shade->SetClippingGroup(true);
    }

    [[nodiscard]] std::vector<Color32> Row() const {
        std::vector<Color32> out(Tile::PIXEL_COUNT);
        std::vector<TileRef> refs;
        Renderer::ComposeTileStraight(canvas, 0, 0, [](const Layer&) { return true; }, refs, out.data());
        out.resize(kSide);
        return out;
    }
};

void ExpectShade(const Doc& doc, bool over_a, bool over_b) {
    const std::vector<Color32> row = doc.Row();
    assert((row[10] == kShade) == over_a);
    assert((row[40] == kShade) == over_b);
    assert(row[25] == kPaper && row[60] == kPaper);
}

void TestWholeFolderIsTheBase() {
    std::cout << "[1] recorta por tudo o que a pasta desenha, comum ou isolada\n";
    Doc doc;
    ExpectShade(doc, true, true);
    doc.folder->SetIsolated(true);
    ExpectShade(doc, true, true);
    doc.b->SetVisible(false);
    ExpectShade(doc, true, false);
    doc.b->SetVisible(true);
    doc.folder->SetVisible(false);
    ExpectShade(doc, false, false);
    assert(doc.Row()[10] == kPaper);

    // Pasta dentro da pasta conta, e a pasta com contorno recorta com a borda junto.
    doc.folder->SetVisible(true);
    Layer* inner = doc.canvas.AddFolder("dentro").get();
    inner->SetParentFolderId(doc.folder->Id());
    doc.b->SetParentFolderId(inner->Id());
    ExpectShade(doc, true, true);
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(kBlue);
    border.SetWidthPx(2);
    border.SetHardness(1);
    doc.folder->SetBorder(border);
    ExpectShade(doc, true, true);
    assert(doc.Row()[20] == kShade);
}

void TestOtherBases() {
    std::cout << "[2] a base continua a camada de baixo quando não há pasta entre elas\n";
    Doc doc;
    Layer* line = doc.canvas.AddLayer("linha").get();
    Fill(*line, kRed, 30, 50);
    line->SetClippingGroup(false);
    Layer* over = doc.canvas.AddLayer("brilho").get();
    Fill(*over, kPaper, 0, kSide);
    over->SetClippingGroup(true);
    assert(doc.Row()[40] == kPaper && doc.Row()[10] == kShade);

    // Pasta sem nenhuma camada não serve de base: vale a camada debaixo dela.
    Doc empty;
    empty.a->SetParentFolderId(0);
    empty.b->SetParentFolderId(0);
    ExpectShade(empty, false, true);
}

void TestScreenFollowsTheBase() {
    std::cout << "[3] mexer dentro da pasta muda o recorte na tela\n";
    Doc doc;
    doc.shade->SetBlendMode(BlendMode::Multiply);
    doc.canvas.SetActiveLayerIndex(static_cast<size_t>(doc.canvas.FindLayerIndexById(doc.a->Id())));
    Renderer renderer(1);
    std::vector<uint8_t> pixels(kSide * kSide * sizeof(Color32));
    TileSurface target{pixels.data(), kSide * static_cast<int>(sizeof(Color32)), kSide, kSide, false};
    renderer.CompositeRect(doc.canvas, target, RectI(0, 0, kSide, kSide));
    assert(pixels[25 * sizeof(Color32)] == kPaper.r);
    doc.a->Grid().SetPixel(25, 0, kRed);
    renderer.CompositeRect(doc.canvas, target, RectI(25, 0, 26, 1));   // só o trecho do toque
    assert(pixels[25 * sizeof(Color32)] < kRed.r / 2);
}

// A base entra com a transparência dela: o conjunto não fica mais opaco por ter camadas recortadas.
void TestTranslucentBase() {
    std::cout << "[5] base translúcida: o conjunto mantém a transparência dela\n";
    constexpr int kTolerance = 1;
    const auto near = [](int a, int b) { return std::abs(a - b) <= kTolerance; };
    Doc doc;
    doc.folder->SetIsolated(true);
    doc.folder->SetOpacity(0.5f);
    Color32 mixed = doc.Row()[10];
    assert(near(mixed.r, (kPaper.r + kShade.r) / 2) && near(mixed.g, (kPaper.g + kShade.g) / 2));
    doc.paper->SetVisible(false);
    assert(near(doc.Row()[10].a, 128) && doc.Row()[10].r == kShade.r);

    // O mesmo com uma camada como base, pela opacidade e pela máscara; e com duas recortadas.
    Canvas canvas(kSide, kSide, 300.0);
    Layer* base = canvas.GetLayer(0);
    Fill(*base, kRed, 0, kSide);
    base->SetOpacity(0.5f);
    for (const Color32 color : {kBlue, kShade}) {
        Layer* over = canvas.AddLayer("recortada").get();
        Fill(*over, color, 0, kSide);
        over->SetOpacity(0.5f);
        over->SetClippingGroup(true);
    }
    const auto pixel = [&canvas](int x) {
        std::vector<Color32> out(Tile::PIXEL_COUNT);
        std::vector<TileRef> refs;
        Renderer::ComposeTileStraight(canvas, 0, 0, [](const Layer&) { return true; }, refs, out.data());
        return out[static_cast<size_t>(x)];
    };
    mixed = pixel(5);
    assert(near(mixed.a, 128));
    assert(near(mixed.r, ((kRed.r + kBlue.r) / 2 + kShade.r) / 2));
    base->EnableMask(true);
    base->MaskGrid().SetPixel(5, 0, Color32(0, 0, 0, 255));
    assert(pixel(5).a == 0 && near(pixel(6).a, 128));

    // Base oculta: a recortada continua aparecendo com o alfa da pintura dela, como antes.
    base->SetVisible(false);
    assert(pixel(6).a > 0);
}

// Agrupar camadas não vizinhas deixa a pasta acima da recortada: a base é a camada de baixo.
void TestFolderAboveIsNotTheBase() {
    std::cout << "[6] pasta acima da recortada não é a base\n";
    Doc doc;
    std::vector<int> order;
    for (const Layer* layer : {doc.paper, doc.a, doc.shade, doc.b, doc.folder}) {
        order.push_back(layer->Id());
    }
    assert(doc.canvas.SetLayerOrder(order) == Status::Success);
    ExpectShade(doc, true, false);
}

void TestSandwich() {
    std::cout << "[4] camada na placa: riscar a recortada vale; riscar dentro da base, não\n";
    Doc doc;
    const LayerSandwich clipped = ResolveLayerSandwich(doc.canvas, *doc.shade);
    assert(clipped.valid && clipped.in_clip_group);
    std::vector<Color32> base(Tile::PIXEL_COUNT);
    std::vector<TileRef> refs;
    assert(ComposeSandwichClipBase(doc.canvas, clipped, 0, 0, refs, base.data()));
    assert(base[10] == kRed && base[25].a == 0 && base[40] == kBlue && base[60].a == 0);
    const LayerSandwich inside = ResolveLayerSandwich(doc.canvas, *doc.a);
    assert(!inside.valid && std::string(inside.why_not) == "camada recortada pela pasta desta");
    assert(ResolveLayerSandwich(doc.canvas, *doc.paper).valid);
}

} // namespace

int main(int, char**) {
    TestWholeFolderIsTheBase();
    TestOtherBases();
    TestScreenFollowsTheBase();
    TestSandwich();
    TestTranslucentBase();
    TestFolderAboveIsNotTheBase();
    std::cout << "ClipToFolder: todos os testes passaram.\n";
    return 0;
}
