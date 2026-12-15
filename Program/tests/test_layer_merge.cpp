// F52 — Mesclar visíveis e Achatar imagem: a camada resultante tem os mesmos pixels que o
// compositor mostra (modos de mesclagem, opacidade, recorte e grupos entram), o que está oculto
// fica (mesclar) ou sai (achatar), e um passo de desfazer devolve a pilha inteira.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/io/image_exporter.hpp"
#include "../src/render/layer_merge.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSize = 96;
constexpr int kBlock = 40;

void PaintBlock(Layer& layer, int x0, int y0, Color32 color) {
    for (int y = y0; y < y0 + kBlock; ++y) {
        for (int x = x0; x < x0 + kBlock; ++x) {
            layer.Grid().SetPixel(x, y, color);
        }
    }
}

std::vector<uint8_t> Screen(const Canvas& canvas) {
    return ImageExporter::RenderToRgba(canvas, /*flatten_paper=*/true).rgba8888;
}

std::vector<int> Stack(const Canvas& canvas) {
    std::vector<int> ids;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        ids.push_back(canvas.GetLayer(i)->Id());
    }
    return ids;
}

// Documento: base, grupo G (meia opacidade) com A (Multiplicar) e B (recorte em A), uma camada
// oculta com tinta e uma pasta vazia do usuário.
struct Doc {
    Canvas canvas{kSize, kSize, 72};
    HistoryManager history;
    Layer* base = nullptr;
    Layer* group = nullptr;
    Layer* a = nullptr;
    Layer* b = nullptr;
    Layer* hidden = nullptr;
    Layer* empty_folder = nullptr;

    Doc() {
        base = canvas.GetLayer(0);
        group = canvas.AddFolder("G").get();
        a = canvas.AddLayer("A").get();
        b = canvas.AddLayer("B").get();
        hidden = canvas.AddLayer("Oculta").get();
        empty_folder = canvas.AddFolder("Vazia").get();
        a->SetParentFolderId(group->Id());
        b->SetParentFolderId(group->Id());
        group->SetOpacity(0.5f);
        a->SetBlendMode(BlendMode::Multiply);
        b->SetClippingGroup(true);
        hidden->SetVisible(false);
        PaintBlock(*base, 10, 10, Color32(230, 200, 60, 255));
        PaintBlock(*a, 30, 20, Color32(60, 120, 230, 255));
        PaintBlock(*b, 50, 40, Color32(220, 40, 40, 200));   // metade cai fora de A: o recorte corta
        PaintBlock(*hidden, 0, 50, Color32(0, 0, 0, 255));
    }
};

void TestMergeVisibleKeepsTheImage() {
    std::cout << "[1] mesclar visiveis: mesma imagem, ocultas e pasta vazia ficam, um passo de desfazer\n";
    Doc d;
    const auto screen_before = Screen(d.canvas);
    const auto stack_before = Stack(d.canvas);
    const int hidden_id = d.hidden->Id();
    const int empty_id = d.empty_folder->Id();

    assert(MergeLayers(d.canvas, &d.history, MergeScope::Visible));
    assert(Screen(d.canvas) == screen_before);                       // o que se vê não mudou
    // Sobram: a oculta, a pasta que já estava vazia e a camada nova, que fica no topo e ativa.
    assert(d.canvas.LayerCount() == 3);
    assert(d.canvas.FindLayerById(hidden_id) != nullptr);
    assert(d.canvas.FindLayerById(empty_id) != nullptr);
    const Layer* merged = d.canvas.GetLayer(d.canvas.LayerCount() - 1);
    assert(merged == d.canvas.ActiveLayer());
    assert(merged->Name() == kMergedLayerName && merged->Type() == LayerType::Raster);
    assert(merged->Mode() == BlendMode::Normal && merged->Opacity() == 1.0f && merged->ParentFolderId() == 0);
    assert(d.history.UndoSteps() == 1);                              // a operação inteira é um passo

    assert(d.history.Undo(d.canvas));
    assert(Stack(d.canvas) == stack_before);                         // mesma pilha, mesma ordem
    assert(d.a->ParentFolderId() == d.group->Id() && d.b->IsClippingGroup());
    assert(Screen(d.canvas) == screen_before);
    assert(d.history.Redo(d.canvas));
    assert(d.canvas.LayerCount() == 3 && Screen(d.canvas) == screen_before);
}

void TestFlattenDiscardsHidden() {
    std::cout << "[2] achatar: sobra uma camada com a mesma imagem; desfazer devolve tudo\n";
    Doc d;
    const auto screen_before = Screen(d.canvas);
    const auto stack_before = Stack(d.canvas);

    assert(MergeLayers(d.canvas, &d.history, MergeScope::Flatten));
    assert(d.canvas.LayerCount() == 1);
    assert(d.canvas.GetLayer(0)->Name() == kFlattenedLayerName);
    assert(Screen(d.canvas) == screen_before);
    assert(d.history.UndoSteps() == 1);

    assert(d.history.Undo(d.canvas));
    assert(Stack(d.canvas) == stack_before);
    assert(!d.hidden->IsVisible() && d.hidden->Grid().GetPixel(5, 60).a == 255);   // a oculta voltou inteira
    assert(Screen(d.canvas) == screen_before);
}

void TestNothingToMerge() {
    std::cout << "[3] uma camada so a mostra: mesclar nao faz nada; achatar so se houver o que descartar\n";
    Canvas single(kSize, kSize, 72);
    HistoryManager history;
    PaintBlock(*single.GetLayer(0), 10, 10, Color32(10, 10, 10, 255));
    assert(!MergeLayers(single, &history, MergeScope::Visible));
    assert(!MergeLayers(single, &history, MergeScope::Flatten));
    assert(single.LayerCount() == 1 && history.UndoSteps() == 0);

    Layer* hidden = single.AddLayer("Oculta").get();
    hidden->SetVisible(false);
    assert(!MergeLayers(single, &history, MergeScope::Visible));     // só uma visível
    assert(MergeLayers(single, &history, MergeScope::Flatten));      // há uma oculta para descartar
    assert(single.LayerCount() == 1);

    Canvas all_hidden(kSize, kSize, 72);
    all_hidden.GetLayer(0)->SetVisible(false);
    assert(!MergeLayers(all_hidden, nullptr, MergeScope::Flatten));  // nada aparece: não apaga o documento
    assert(all_hidden.LayerCount() == 1);
}

void TestLineworkBecomesPixels() {
    std::cout << "[4] camada Linework entra como pixels\n";
    Canvas canvas(kSize, kSize, 72);
    Layer* lines = canvas.AddLayer("Linhas", LayerType::VectorLinework).get();
    PaintBlock(*canvas.GetLayer(0), 10, 10, Color32(200, 200, 200, 255));
    PaintBlock(*lines, 20, 20, Color32(0, 0, 0, 255));               // grade rasterizada da camada vetorial
    const auto screen_before = Screen(canvas);
    assert(MergeLayers(canvas, nullptr, MergeScope::Visible));
    assert(canvas.LayerCount() == 1 && !canvas.GetLayer(0)->IsLinework());
    assert(Screen(canvas) == screen_before);
}

} // namespace

int main(int, char**) {
    TestMergeVisibleKeepsTheImage();
    TestFlattenDiscardsHidden();
    TestNothingToMerge();
    TestLineworkBecomesPixels();
    std::cout << "OK\n";
    return 0;
}
