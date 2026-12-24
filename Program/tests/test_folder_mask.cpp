// F25 — máscara de pasta: esconde o que está dentro dela, sem tocar os pixels. Numa pasta comum vale
// camada por camada, como a opacidade dela; na isolada ou com contorno, vale no conjunto.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/layers/layer_mask.hpp"
#include "../src/core/layers/layer_tree.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/io/psd_reader.hpp"
#include "../src/io/psd_writer.hpp"
#include "../src/render/layer_merge.hpp"
#include "../src/render/layer_sandwich.hpp"
#include "../src/render/renderer.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSide = 64;
constexpr int kHalf = kSide / 2;
constexpr int kRounding = 2;
const Color32 kPaperBlue(40, 90, 200, 255);
const Color32 kOrange(230, 140, 30, 180);
const Color32 kGreen(30, 200, 90, 255);
const Color32 kPink(240, 60, 160, 255);

void Fill(SparseGrid& grid, Color32 color, int x0 = 0, int x1 = kSide) {
    for (int y = 0; y < kSide; ++y) {
        for (int x = x0; x < x1; ++x) {
            grid.SetPixel(x, y, color);
        }
    }
}

// A máscara de `layer` esconde `amount` nas colunas [x0, x1).
void Hide(Layer& layer, uint8_t amount, int x0, int x1) {
    layer.EnableMask(true);
    Fill(layer.MaskGrid(), Color32(0, 0, 0, amount), x0, x1);
    layer.BumpRevision();
}

// Fundo; "a" (em Multiplicar), "b" e "c" (recortada por "b") numa pasta; nada por cima.
struct Doc {
    Canvas canvas{kSide, kSide, 300.0};
    Layer* back = nullptr;
    Layer* a = nullptr;
    Layer* b = nullptr;
    Layer* c = nullptr;
    Layer* folder = nullptr;

    Doc() {
        back = canvas.GetLayer(0);
        a = canvas.AddLayer("a").get();
        b = canvas.AddLayer("b").get();
        c = canvas.AddLayer("c").get();
        folder = canvas.AddFolder("Pasta").get();
        for (Layer* layer : {a, b, c}) {
            layer->SetParentFolderId(folder->Id());
        }
        Fill(back->Grid(), kPaperBlue);
        Fill(a->Grid(), kOrange);
        Fill(b->Grid(), kGreen, 16, 48);
        Fill(c->Grid(), kPink, 24, 64);
        a->SetBlendMode(BlendMode::Multiply);
        c->SetClippingGroup(true);
    }
};

std::vector<Color32> Composite(const Canvas& canvas) {
    std::vector<Color32> out(Tile::PIXEL_COUNT, Color32::Transparent());
    std::vector<TileRef> refs;
    Renderer::ComposeTileStraight(canvas, 0, 0, [](const Layer&) { return true; }, refs, out.data());
    return out;
}

bool Near(Color32 p, Color32 q, int tolerance = kRounding) {
    return std::abs(p.r - q.r) <= tolerance && std::abs(p.g - q.g) <= tolerance &&
           std::abs(p.b - q.b) <= tolerance && std::abs(p.a - q.a) <= tolerance;
}

// Metade esquerda escondida: ali só o fundo; na direita, igual a sem máscara.
void ExpectLeftHidden(const std::vector<Color32>& masked, const std::vector<Color32>& before) {
    for (int x = 0; x < kSide; ++x) {
        const size_t i = static_cast<size_t>(x);
        assert(masked[i] == (x < kHalf ? kPaperBlue : before[i]));
    }
}

void TestHidesWhatIsInside() {
    std::cout << "[1] máscara nova não muda nada; escondendo, some tudo o que está dentro (recorte também)\n";
    for (const bool isolated : {false, true}) {
        Doc doc;
        doc.folder->SetIsolated(isolated);
        const std::vector<Color32> before = Composite(doc.canvas);
        doc.folder->EnableMask(true);
        assert(Composite(doc.canvas) == before);
        Hide(*doc.folder, 255, 0, kHalf);
        ExpectLeftHidden(Composite(doc.canvas), before);
        doc.folder->SetMaskActive(false);
        assert(Composite(doc.canvas) == before);
        doc.folder->SetMaskActive(true);
        // Dentro de outra pasta com máscara: as duas valem.
        Layer* outer = doc.canvas.AddFolder("fora").get();
        doc.folder->SetParentFolderId(outer->Id());
        Hide(*outer, 255, 48, kSide);
        const std::vector<Color32> both = Composite(doc.canvas);
        assert(both[0] == kPaperBlue && both[kSide - 1] == kPaperBlue && both[40] == before[40]);
    }
}

void TestPartialIsLikeOpacity() {
    std::cout << "[2] meio à mostra dá a imagem da pasta com aquela opacidade\n";
    constexpr uint8_t kHide = 102;   // 40% escondido
    for (const bool isolated : {false, true}) {
        Doc doc;
        doc.folder->SetIsolated(isolated);
        doc.folder->SetOpacity(0.6f);
        const std::vector<Color32> expected = Composite(doc.canvas);
        doc.folder->SetOpacity(1.0f);
        Hide(*doc.folder, kHide, 0, kSide);
        const std::vector<Color32> masked = Composite(doc.canvas);
        for (size_t x = 0; x < kSide; ++x) {
            assert(Near(masked[x], expected[x]));
        }
    }
}

void TestBorder() {
    std::cout << "[3] pasta com contorno: a borda segue o que a máscara deixa; a da pasta de fora corta a borda\n";
    BorderEffect border;
    border.SetEnabled(true);
    border.SetColor(Color32(255, 0, 0, 255));
    border.SetWidthPx(4);
    border.SetHardness(1);
    const auto is_red = [](Color32 p) { return p.r > 200 && p.g < 60 && p.b < 60; };
    Doc doc;
    doc.a->SetVisible(false);
    doc.c->SetVisible(false);
    doc.folder->SetBorder(border);
    assert(is_red(Composite(doc.canvas)[14]));
    Hide(*doc.folder, 255, 0, kHalf);
    const std::vector<Color32> cut = Composite(doc.canvas);
    assert(cut[14] == kPaperBlue && is_red(cut[kHalf - 2]) && cut[40] == kGreen);
    Layer* outer = doc.canvas.AddFolder("fora").get();
    doc.folder->SetParentFolderId(outer->Id());
    Hide(*outer, 255, 0, kHalf);
    assert(Composite(doc.canvas)[kHalf - 2] == kPaperBlue && Composite(doc.canvas)[40] == kGreen);

    Doc leaf;   // camada com contorno dentro da pasta com máscara: a máscara vale uma vez só, sobre a borda
    leaf.a->SetVisible(false);
    leaf.c->SetVisible(false);
    leaf.b->SetBorder(border);
    Hide(*leaf.folder, 128, 0, kSide);
    const Color32 seen = Composite(leaf.canvas)[30];
    assert(Near(seen, Color32((kGreen.r + kPaperBlue.r) / 2, (kGreen.g + kPaperBlue.g) / 2,
                              (kGreen.b + kPaperBlue.b) / 2, 255)));
}

void TestPickerAndScreen() {
    std::cout << "[4] o conta-gotas lê o que está na tela, e a tela (com cache) acompanha a máscara\n";
    for (const bool isolated : {false, true}) {
        Doc doc;
        doc.c->SetVisible(false);   // o conta-gotas não olha recorte
        doc.folder->SetIsolated(isolated);
        Layer* top = doc.canvas.AddLayer("topo").get();
        Fill(top->Grid(), Color32(0, 0, 0, 10));
        doc.canvas.SetActiveLayerIndex(doc.canvas.LayerCount() - 1);
        Renderer renderer(1);
        const auto screen = [&]() {
            std::vector<uint8_t> pixels(kSide * kSide * sizeof(Color32));
            TileSurface target{pixels.data(), kSide * static_cast<int>(sizeof(Color32)), kSide, kSide, false};
            renderer.CompositeRect(doc.canvas, target, RectI(0, 0, kSide, kSide));
            return pixels;
        };
        std::vector<uint8_t> last = screen();
        const auto changes = [&]() {
            std::vector<uint8_t> now = screen();
            std::swap(now, last);
            return now != last;
        };
        assert(!changes());
        Hide(*doc.folder, 90, 0, kHalf);
        assert(changes());
        doc.folder->MaskGrid().SetPixel(3, 3, Color32(0, 0, 0, 255));
        assert(changes() && !changes());
        doc.folder->SetMaskActive(false);
        assert(changes());
        doc.folder->SetMaskActive(true);
        assert(changes());
        const std::vector<Color32> shown = Composite(doc.canvas);
        for (const int x : {5, 20, 40, 60}) {
            assert(Near(doc.canvas.SampleCompositedPixel(x, 0), shown[static_cast<size_t>(x)]));
        }
    }
}

void TestOperationsAndTargets() {
    std::cout << "[5] criar, inverter, desfazer; unir não vale em pasta; mover a pasta alcança a máscara\n";
    Doc doc;
    HistoryManager history;
    const int id = doc.folder->Id();
    const std::vector<Color32> before = Composite(doc.canvas);
    assert(LayerMaskOps::Add(doc.canvas, history, id) && doc.folder->HasMask());
    assert(LayerMaskOps::Invert(doc.canvas, history, id));
    assert(Composite(doc.canvas)[10] == kPaperBlue);
    assert(!LayerMaskOps::Apply(doc.canvas, history, id));
    const std::vector<int> all = CollectGestureTargets(doc.canvas, {id});
    assert(std::find(all.begin(), all.end(), id) != all.end());
    doc.canvas.SetActiveLayerIndex(1);
    const std::vector<int> child = CollectGestureTargets(doc.canvas, {doc.a->Id()});
    assert(child == std::vector<int>{doc.a->Id()});
    assert(history.Undo(doc.canvas) && Composite(doc.canvas) == before);
    assert(history.Undo(doc.canvas) && !doc.folder->HasMask());
    assert(history.Redo(doc.canvas) && history.Redo(doc.canvas) && Composite(doc.canvas)[10] == kPaperBlue);
}

void TestFilesAndMerge() {
    std::cout << "[6] .draw e .psd vão e voltam; mesclar visíveis dá a mesma imagem\n";
    const std::string path = (std::filesystem::temp_directory_path() / "draw_test_folder_mask.psd").string();
    for (const bool isolated : {false, true}) {
        Doc doc;
        doc.folder->SetIsolated(isolated);
        Hide(*doc.folder, 200, 4, kHalf);
        doc.folder->MaskGrid().SetPixel(50, 9, Color32(0, 0, 0, 77));
        const std::vector<Color32> shown = Composite(doc.canvas);

        std::vector<uint8_t> bytes;
        assert(DrawIO::SaveToBuffer(doc.canvas, bytes) == Status::Success);
        Canvas back;
        assert(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), back) == Status::Success);
        assert(back.FindLayerById(doc.folder->Id())->MaskHides() && Composite(back) == shown);

        for (const bool active : {false, true}) {
            doc.folder->SetMaskActive(active);
            assert(PsdWriter::SaveToFile(path, doc.canvas) == Status::Success);
            Canvas psd;
            assert(PsdReader::LoadFromFile(path, psd) == Status::Success);
            const Layer* folder = psd.GetLayer(4);
            assert(folder->Type() == LayerType::Folder && folder->HasMask() && folder->IsMaskActive() == active);
            assert(folder->MaskGrid().GetPixel(50, 9).a == 77 && Composite(psd) == Composite(doc.canvas));
        }
        assert(MergeLayers(doc.canvas, nullptr, MergeScope::Flatten) && Composite(doc.canvas) == shown);
    }
    std::filesystem::remove(path);
}

void TestSandwich() {
    std::cout << "[7] camada na placa: a cobertura leva a máscara das pastas em volta\n";
    Doc doc;
    doc.c->SetVisible(false);
    assert(!ResolveLayerSandwich(doc.canvas, *doc.b).layer_covered);
    Hide(*doc.folder, 255, 0, kHalf);
    Hide(*doc.b, 100, 0, kSide);
    const LayerSandwich sandwich = ResolveLayerSandwich(doc.canvas, *doc.b);
    assert(sandwich.valid && sandwich.layer_covered && !sandwich.simple);
    std::vector<uint8_t> cover(Tile::PIXEL_COUNT);
    ComposeSandwichCover(doc.canvas, sandwich, 0, 0, cover.data());
    assert(cover[0] == 0 && cover[kSide - 1] == 155);
}

} // namespace

int main(int, char**) {
    TestHidesWhatIsInside();
    TestPartialIsLikeOpacity();
    TestBorder();
    TestPickerAndScreen();
    TestOperationsAndTargets();
    TestFilesAndMerge();
    TestSandwich();
    std::cout << "FolderMask: todos os testes passaram.\n";
    return 0;
}
