// F52 — Mesclar visíveis e Achatar imagem: a camada resultante tem os mesmos pixels que o
// compositor mostra (modos de mesclagem, opacidade, recorte e grupos entram), o que está oculto
// fica (mesclar) ou sai (achatar), e um passo de desfazer devolve a pilha inteira.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/io/image_exporter.hpp"
#include "../src/render/layer_merge.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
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

// Maior diferença por canal entre duas imagens do mesmo tamanho.
int MaxDifference(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    assert(a.size() == b.size());
    int worst = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        worst = std::max(worst, std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i])));
    }
    return worst;
}

void MergeDownRecorded(Canvas& canvas, HistoryManager& history, size_t index) {
    const LayerPtr upper = canvas.GetLayer(index)->Clone();
    const LayerPtr lower = canvas.GetLayer(index - 1)->Clone();
    assert(canvas.MergeLayerDown(index) == Status::Success);
    history.RecordMergeDown(upper, lower);
}

// Mesclar abaixo uma camada recortada: a tinta que o recorte escondia não volta.
void TestMergeDownKeepsTheClip() {
    std::cout << "[mesclar abaixo] o recorte continua cortado, com modo, opacidade e base translucida\n";
    for (const uint8_t base_alpha : {uint8_t{255}, uint8_t{120}}) {
        for (const BlendMode mode : {BlendMode::Normal, BlendMode::Multiply}) {
            Canvas canvas(kSize, kSize, 72);
            Layer* base = canvas.GetLayer(0);
            PaintBlock(*base, 10, 10, Color32(200, 120, 60, base_alpha));
            Layer* clipped = canvas.AddLayer("Recorte").get();
            PaintBlock(*clipped, 30, 30, Color32(40, 60, 230, 255));   // metade fora da base
            clipped->SetClippingGroup(true);
            clipped->SetBlendMode(mode);
            clipped->SetOpacity(0.7f);
            const auto before = Screen(canvas);
            assert(canvas.MergeLayerDown(1) == Status::Success);
            assert(canvas.GetLayer(0)->Grid().GetPixel(60, 60).a == 0);
            assert(canvas.GetLayer(0)->Grid().GetPixel(40, 40).a == base_alpha);
            assert(MaxDifference(Screen(canvas), before) <= 1);
        }
    }
}

// O que a opacidade e a cor da camada de baixo mostravam vai para os pixels, e ela fica em 100%: a tinta
// da de cima não desbota junto. O caso do usuário é 84% sobre 32%.
void TestMergeDownBakesTheLook() {
    std::cout << "[mesclar abaixo] opacidade e cor da de baixo entram nos pixels; sobra 100%\n";
    for (const bool colored : {false, true}) {
        for (const bool clipped : {false, true}) {
            for (const BlendMode lower_mode : {BlendMode::Normal, BlendMode::Multiply}) {
                Canvas canvas(kSize, kSize, 72);
                HistoryManager history;
                Layer* lower = canvas.GetLayer(0);
                PaintBlock(*lower, 10, 10, Color32(90, 90, 90, 255));
                lower->SetOpacity(0.32f);
                lower->SetBlendMode(lower_mode);
                lower->SetLayerColor(Color32(200, 30, 60, 255));
                lower->SetLayerColorEnabled(colored);
                Layer* upper = canvas.AddLayer("Traço").get();
                PaintBlock(*upper, 30, 30, Color32(10, 10, 10, 255));
                upper->SetOpacity(0.84f);
                upper->SetClippingGroup(clipped);
                const auto before = Screen(canvas);

                MergeDownRecorded(canvas, history, 1);
                const Layer& merged = *canvas.GetLayer(0);
                assert(merged.Opacity() == 1.0f && !merged.HasLayerColor() && merged.Mode() == lower_mode);
                assert(MaxDifference(Screen(canvas), before) <= 2);
                const auto after = Screen(canvas);
                history.Undo(canvas);
                assert(Screen(canvas) == before && canvas.GetLayer(0)->Opacity() == 0.32f);
                history.Redo(canvas);
                assert(Screen(canvas) == after && canvas.GetLayer(0)->Opacity() == 1.0f);
            }
        }
    }
}

// Duas recortadas na mesma base: juntas continuam uma recortada, sem perder a tinta escondida.
void TestMergeDownBetweenClipped() {
    std::cout << "[mesclar abaixo] recortada sobre recortada continua recortada\n";
    Canvas canvas(kSize, kSize, 72);
    PaintBlock(*canvas.GetLayer(0), 10, 10, Color32(200, 120, 60, 255));
    for (const int at : {30, 36}) {
        Layer* clipped = canvas.AddLayer("Recorte").get();
        PaintBlock(*clipped, at, at, Color32(static_cast<uint8_t>(at), 60, 230, 255));
        clipped->SetClippingGroup(true);
    }
    const auto before = Screen(canvas);
    assert(canvas.MergeLayerDown(2) == Status::Success);
    assert(canvas.LayerCount() == 2 && canvas.GetLayer(1)->IsClippingGroup());
    assert(canvas.GetLayer(1)->Grid().GetPixel(70, 70).a == 255);
    assert(Screen(canvas) == before);
}

// Desfazer e refazer, com ids que não batem com as posições e máscara na de cima.
void TestMergeDownUndoRedo() {
    std::cout << "[mesclar abaixo] desfazer e refazer, varias vezes\n";
    Canvas canvas(kSize, kSize, 72);
    HistoryManager history;
    for (int i = 0; i < 3; ++i) {
        canvas.AddLayer("Sai");
    }
    for (int i = 0; i < 3; ++i) {
        assert(canvas.RemoveLayer(1) == Status::Success);
    }
    PaintBlock(*canvas.GetLayer(0), 0, 0, Color32(10, 200, 10, 255));
    PaintBlock(*canvas.AddLayer("Base"), 10, 10, Color32(200, 120, 60, 255));
    Layer* clipped = canvas.AddLayer("Recorte").get();
    PaintBlock(*clipped, 30, 30, Color32(40, 60, 230, 255));
    clipped->SetClippingGroup(true);
    clipped->EnableMask(true);
    clipped->MaskGrid().SetPixel(35, 35, Color32(0, 0, 0, 255));

    const auto screen = Screen(canvas);
    const auto stack = Stack(canvas);
    MergeDownRecorded(canvas, history, 2);
    const auto merged_screen = Screen(canvas);
    const auto merged_stack = Stack(canvas);
    for (int round = 0; round < 3; ++round) {
        history.Undo(canvas);
        assert(Stack(canvas) == stack);
        assert(Screen(canvas) == screen);
        assert(canvas.GetLayer(1)->Grid().GetPixel(40, 40) == Color32(200, 120, 60, 255));
        assert(canvas.GetLayer(2)->Grid().GetPixel(60, 60).a == 255 && canvas.GetLayer(2)->HasMask());
        history.Redo(canvas);
        assert(Stack(canvas) == merged_stack);
        assert(Screen(canvas) == merged_screen);
    }
}

// Pasta não tem pixels: a tinta mesclada nela sumiria, e mesclar a pasta soltaria o que tem dentro.
void TestMergeDownRefusesFolders() {
    std::cout << "[mesclar abaixo] recusa pasta em cima ou embaixo e Linework embaixo, sem mexer em nada\n";
    Canvas canvas(kSize, kSize, 72);
    Layer* inside = canvas.AddLayer("Dentro").get();
    Layer* folder = canvas.AddFolder("Pasta").get();
    inside->SetParentFolderId(folder->Id());
    PaintBlock(*inside, 10, 10, Color32(200, 120, 60, 255));
    PaintBlock(*canvas.AddLayer("Cima"), 30, 30, Color32(40, 60, 230, 255));
    const auto screen = Screen(canvas);
    const auto stack = Stack(canvas);
    for (const size_t index : {size_t{3}, size_t{2}}) {
        assert(canvas.MergeLayerDown(index) == Status::InvalidParam);
        assert(Stack(canvas) == stack && Screen(canvas) == screen);
    }

    canvas.AddLayer("Linework", LayerType::VectorLinework);
    canvas.AddLayer("Tinta");
    assert(canvas.MergeLayerDown(5) == Status::InvalidParam && canvas.LayerCount() == 6);
}

} // namespace

int main(int, char**) {
    TestMergeVisibleKeepsTheImage();
    TestFlattenDiscardsHidden();
    TestNothingToMerge();
    TestLineworkBecomesPixels();
    TestMergeDownKeepsTheClip();
    TestMergeDownBakesTheLook();
    TestMergeDownBetweenClipped();
    TestMergeDownUndoRedo();
    TestMergeDownRefusesFolders();
    std::cout << "OK\n";
    return 0;
}
