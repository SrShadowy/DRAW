#include "../src/core/canvas.hpp"
#include "../src/core/selection.hpp"
#include "../src/core/history_manager.hpp"
#include <iostream>
#include <cassert>

using namespace Draw;

static void TestWandEmptyCanvas() {
    std::cout << "[Test 1] Varinha em canvas vazio (1920x1080 > 1024px e > 1M px)..." << std::endl;
    Canvas canvas(1920, 1080);
    Selection sel;

    // Clicar no centro do canvas vazio
    sel.SelectWand(canvas, 960, 540, 10);

    assert(sel.HasSelection());
    assert(sel.Kind() == SelectionKind::Mask);
    assert(sel.Bounds().x0 == 0);
    assert(sel.Bounds().y0 == 0);
    assert(sel.Bounds().x1 == 1920);
    assert(sel.Bounds().y1 == 1080);

    // Cantos extremos e centro devem estar selecionados
    assert(sel.IsSelected(0, 0));
    assert(sel.IsSelected(1919, 0));
    assert(sel.IsSelected(0, 1079));
    assert(sel.IsSelected(1919, 1079));
    assert(sel.IsSelected(960, 540));
    assert(sel.IsSelected(100, 100));
    assert(sel.IsSelected(1500, 900));

    std::cout << "  -> Varinha preencheu 100% dos 2.073.600 pixels sem truncamento!" << std::endl;
}

static void TestWandWithObstacle() {
    std::cout << "[Test 2] Varinha com obstáculo desenhado..." << std::endl;
    Canvas canvas(600, 600);
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);

    // Desenhar obstáculo sólido vermelho de (200, 200) até (400, 400)
    Color32 red(255, 0, 0, 255);
    for (int32_t y = 200; y <= 400; ++y) {
        for (int32_t x = 200; x <= 400; ++x) {
            layer->Grid().SetPixel(x, y, red);
        }
    }

    Selection sel;

    // Clicar fora do obstáculo (no vazio em 50, 50)
    sel.SelectWand(canvas, 50, 50, 10);
    assert(sel.HasSelection());
    assert(sel.Bounds().x0 == 0);
    assert(sel.Bounds().y0 == 0);
    assert(sel.Bounds().x1 == 600);
    assert(sel.Bounds().y1 == 600);

    // Fora deve estar selecionado
    assert(sel.IsSelected(50, 50));
    assert(sel.IsSelected(550, 550));
    assert(sel.IsSelected(100, 500));
    assert(sel.IsSelected(500, 100));

    // Dentro do bloco vermelho NÃO deve estar selecionado
    assert(!sel.IsSelected(300, 300));
    assert(!sel.IsSelected(250, 250));

    // Agora clicar DENTRO do bloco vermelho
    sel.SelectWand(canvas, 300, 300, 10);
    assert(sel.HasSelection());
    assert(sel.Bounds().x0 == 200);
    assert(sel.Bounds().y0 == 200);
    assert(sel.Bounds().x1 == 401);
    assert(sel.Bounds().y1 == 401);

    // Dentro do bloco vermelho deve estar selecionado
    assert(sel.IsSelected(300, 300));
    assert(sel.IsSelected(200, 200));
    assert(sel.IsSelected(400, 400));

    // Fora do bloco NÃO deve estar selecionado
    assert(!sel.IsSelected(50, 50));
    assert(!sel.IsSelected(550, 550));

    std::cout << "  -> Varinha respeitou perfeitamente os limites do obstáculo e interior!" << std::endl;
}

static void TestCropHistoryUndoRedo() {
    std::cout << "[Test 3] Desfazer e Refazer de Recortar (Crop)..." << std::endl;
    Canvas canvas(800, 600);
    HistoryManager history;

    Layer* l1 = canvas.ActiveLayer();
    auto l2 = canvas.AddLayer("Camada 2");
    assert(l1 != nullptr && l2 != nullptr);

    Color32 blue(0, 0, 255, 255);
    Color32 green(0, 255, 0, 255);

    l1->Grid().SetPixel(250, 250, blue);
    l2->Grid().SetPixel(350, 350, green);

    // Preparar dados de histórico de recorte idêntico a CanvasSelectionHandler::CropCanvas
    auto crop_data = std::make_shared<CropCanvasData>();
    crop_data->old_width = canvas.Width();
    crop_data->old_height = canvas.Height();
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* l = canvas.GetLayer(i);
        if (l) crop_data->old_layer_grids.emplace_back(l->Id(), l->Grid());
    }

    RectI crop_rect(200, 200, 600, 500); // 400 x 300
    Status st = canvas.Crop(crop_rect);
    assert(st == Status::Success);
    assert(canvas.Width() == 400);
    assert(canvas.Height() == 300);

    crop_data->new_width = canvas.Width();
    crop_data->new_height = canvas.Height();
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* l = canvas.GetLayer(i);
        if (l) crop_data->new_layer_grids.emplace_back(l->Id(), l->Grid());
    }
    history.RecordCrop(std::move(crop_data));

    // Verificar pixels deslocados
    assert(l1->Grid().GetPixel(50, 50) == blue);
    assert(l2->Grid().GetPixel(150, 150) == green);
    assert(history.CanUndo());

    // Executar Undo
    bool undo_ok = history.Undo(canvas);
    assert(undo_ok);
    assert(canvas.Width() == 800);
    assert(canvas.Height() == 600);

    // Verificar pixels nas coordenadas originais
    assert(l1->Grid().GetPixel(250, 250) == blue);
    assert(l2->Grid().GetPixel(350, 350) == green);
    assert(l1->Grid().GetPixel(50, 50) == Color32(0, 0, 0, 0));
    assert(history.CanRedo());
    std::cout << "  -> Desfazer (Undo) restaurou perfeitamente 800x600 e coordenadas originais!" << std::endl;

    // Executar Redo
    bool redo_ok = history.Redo(canvas);
    assert(redo_ok);
    assert(canvas.Width() == 400);
    assert(canvas.Height() == 300);
    assert(l1->Grid().GetPixel(50, 50) == blue);
    assert(l2->Grid().GetPixel(150, 150) == green);
    std::cout << "  -> Refazer (Redo) reaplicou recorte 400x300 com sucesso!" << std::endl;
}

int main(int, char**) {
    std::cout << "=== Teste de Varinha Mágica e Desfazer de Recorte ===" << std::endl;
    TestWandEmptyCanvas();
    TestWandWithObstacle();
    TestCropHistoryUndoRedo();
    std::cout << "TODOS OS TESTES DE VARINHA E RECORTE PASSARAM COM SUCESSO!" << std::endl;
    return 0;
}
