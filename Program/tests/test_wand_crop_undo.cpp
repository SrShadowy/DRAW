#include "../src/core/canvas/canvas.hpp"
#include "../src/core/selection/selection.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/history/history_operations.hpp"
#include <iostream>
#include <cassert>
#include <memory>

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

static void TestSelectionSameState() {
    std::cout << "[Test 4] SameState compara máscara por conteúdo, não por revisão..." << std::endl;
    SparseGrid a;
    a.SetPixel(10, 10, Color32(255, 255, 255, 255));
    SparseGrid b;
    b.SetPixel(10, 10, Color32(255, 255, 255, 255));

    Selection first;
    first.SelectMask(std::move(a), RectI(5, 5, 20, 20));
    Selection second;
    second.SelectMask(std::move(b), RectI(5, 5, 20, 20));

    assert(first.Revision() != second.Revision());
    assert(first.SameState(second));

    SparseGrid changed;
    changed.SetPixel(11, 10, Color32(255, 255, 255, 255));
    second.SelectMask(std::move(changed), RectI(5, 5, 20, 20));
    assert(!first.SameState(second));
}

static void TestSelectionHistoryUndoRedo() {
    std::cout << "[Test 5] Seleção é um passo próprio no histórico (desfazer/refazer)..." << std::endl;
    Canvas canvas(100, 100);
    HistoryManager history;

    Selection before = canvas.GetSelection().SharedSnapshot();
    canvas.GetSelection().SelectRect(RectI(10, 10, 50, 50));
    history.RecordSelection(before, canvas.GetSelection().SharedSnapshot(), "Seleção: Retângulo");
    assert(history.UndoSteps() == 1);

    assert(history.Undo(canvas));
    assert(!canvas.GetSelection().HasSelection());
    assert(history.Redo(canvas));
    assert(canvas.GetSelection().Kind() == SelectionKind::Rect);
    assert(canvas.GetSelection().Bounds().x0 == 10 && canvas.GetSelection().Bounds().x1 == 50);

    // Sem mudança de estado não empilha nada, mesmo com revisões diferentes.
    const size_t steps = history.UndoSteps();
    history.RecordSelection(canvas.GetSelection().SharedSnapshot(),
                            canvas.GetSelection().SharedSnapshot(), "Sem mudança");
    assert(history.UndoSteps() == steps);

    before = canvas.GetSelection().SharedSnapshot();
    canvas.GetSelection().SelectAll(100, 100);
    history.RecordSelection(before, canvas.GetSelection().SharedSnapshot(), "Selecionar Tudo");
    assert(history.Undo(canvas));
    assert(canvas.GetSelection().Bounds().x1 == 50);

    before = canvas.GetSelection().SharedSnapshot();
    canvas.GetSelection().Invert(100, 100);
    history.RecordSelection(before, canvas.GetSelection().SharedSnapshot(), "Inverter Seleção");
    assert(!canvas.GetSelection().IsSelected(10, 10));
    assert(canvas.GetSelection().IsSelected(0, 0));
    assert(history.Undo(canvas));
    assert(canvas.GetSelection().IsSelected(10, 10));

    before = canvas.GetSelection().SharedSnapshot();
    canvas.GetSelection().Clear();
    history.RecordSelection(before, canvas.GetSelection().SharedSnapshot(), "Desmarcar");
    assert(!canvas.GetSelection().HasSelection());
    assert(history.Undo(canvas));
    assert(canvas.GetSelection().HasSelection());
}

static void TestCropRestoresSelection() {
    std::cout << "[Test 6] Recortar anexa a seleção ao mesmo passo de desfazer..." << std::endl;
    Canvas canvas(800, 600);
    HistoryManager history;
    canvas.GetSelection().SelectRect(RectI(200, 200, 600, 500));
    const Selection selection_before = canvas.GetSelection().SharedSnapshot();

    auto crop_data = std::make_shared<CropCanvasData>();
    crop_data->old_width = canvas.Width();
    crop_data->old_height = canvas.Height();
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* l = canvas.GetLayer(i);
        if (l) {
            crop_data->old_layer_grids.emplace_back(l->Id(), l->Grid());
        }
    }

    assert(canvas.Crop(RectI(200, 200, 600, 500)) == Status::Success);
    assert(!canvas.GetSelection().HasSelection());
    crop_data->new_width = canvas.Width();
    crop_data->new_height = canvas.Height();
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        Layer* l = canvas.GetLayer(i);
        if (l) {
            crop_data->new_layer_grids.emplace_back(l->Id(), l->Grid());
        }
    }

    history.RecordCrop(std::move(crop_data));
    history.AttachSelectionToLast(selection_before, canvas.GetSelection().SharedSnapshot());

    assert(history.Undo(canvas));
    assert(canvas.Width() == 800 && canvas.Height() == 600);
    assert(canvas.GetSelection().HasSelection());
    assert(canvas.GetSelection().Bounds().x0 == 200 && canvas.GetSelection().Bounds().x1 == 600);

    assert(history.Redo(canvas));
    assert(canvas.Width() == 400 && canvas.Height() == 300);
    assert(!canvas.GetSelection().HasSelection());
}

static void TestResizeRestoresSelection() {
    std::cout << "[Test 7] Redimensionar devolve a seleção antes/depois no undo/redo..." << std::endl;
    Canvas canvas(100, 100);
    HistoryManager history;
    canvas.GetSelection().SelectRect(RectI(10, 10, 40, 40));
    const Selection selection_before = canvas.GetSelection().SharedSnapshot();

    auto resize_data = std::make_shared<CropCanvasData>();
    CaptureCanvasSizeSnapshot(canvas, *resize_data, /*previous=*/true);
    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);
    CaptureCanvasSizeSnapshot(canvas, *resize_data, /*previous=*/false);
    history.RecordCanvasResize(std::move(resize_data));
    history.AttachSelectionToLast(selection_before, canvas.GetSelection().SharedSnapshot());

    assert(canvas.GetSelection().Bounds().x0 == 60 && canvas.GetSelection().Bounds().y0 == 40);
    assert(history.Undo(canvas));
    assert(canvas.Width() == 100 && canvas.Height() == 100);
    assert(canvas.GetSelection().Bounds().x0 == 10 && canvas.GetSelection().Bounds().y0 == 10);
    assert(history.Redo(canvas));
    assert(canvas.GetSelection().Bounds().x0 == 60 && canvas.GetSelection().Bounds().y0 == 40);
}

static Selection MakeBlockMask(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    SparseGrid grid;
    for (int32_t y = y0; y < y1; ++y) {
        for (int32_t x = x0; x < x1; ++x) {
            grid.SetPixel(x, y, Color32(255, 255, 255, 255));
        }
    }
    Selection sel;
    sel.SelectMask(std::move(grid), RectI(x0, y0, x1, y1));
    return sel;
}

static void TestSelectionMorphShapes() {
    std::cout << "[Test 8] Expandir/Encolher a borda (reto, redondo, máscara)..." << std::endl;

    // Retângulo com canto reto: cresce e volta, preso ao canvas.
    Selection sel;
    sel.SelectRect(RectI(10, 10, 40, 40));
    sel.Morph(5, false, 100, 100);
    assert(sel.Kind() == SelectionKind::Rect);
    assert(sel.Bounds().x0 == 5 && sel.Bounds().y0 == 5 && sel.Bounds().x1 == 45 && sel.Bounds().y1 == 45);
    sel.Morph(-5, false, 100, 100);
    assert(sel.Bounds().x0 == 10 && sel.Bounds().x1 == 40);
    sel.SelectRect(RectI(0, 0, 100, 100));
    sel.Morph(-5, false, 100, 100);
    assert(sel.Bounds().x0 == 5 && sel.Bounds().y0 == 5 && sel.Bounds().x1 == 95 && sel.Bounds().y1 == 95);
    sel.Morph(50, false, 100, 100);
    assert(sel.Bounds().x0 == 0 && sel.Bounds().y0 == 0 && sel.Bounds().x1 == 100 && sel.Bounds().y1 == 100);
    sel.SelectRect(RectI(10, 10, 40, 40));
    sel.Morph(-50, false, 100, 100);
    assert(!sel.HasSelection());

    // Arredondar canto: o retângulo vira máscara redonda (quina de fora, centro dentro).
    sel.SelectRect(RectI(20, 20, 60, 60));
    sel.Morph(10, true, 100, 100);
    assert(sel.Kind() == SelectionKind::Mask);
    assert(sel.Bounds().x0 == 10 && sel.Bounds().y0 == 10 && sel.Bounds().x1 == 70 && sel.Bounds().y1 == 70);
    assert(!sel.IsSelected(10, 10) && !sel.IsSelected(69, 69));
    assert(sel.IsSelected(40, 40) && sel.IsSelected(15, 20));
    sel.SelectRect(RectI(20, 20, 60, 60));
    sel.Morph(-5, true, 100, 100);
    assert(sel.Bounds().x0 == 25 && sel.Bounds().x1 == 55);
    assert(!sel.IsSelected(25, 25) && sel.IsSelected(40, 40));

    // Máscara, canto reto (elemento quadrado).
    Selection block = MakeBlockMask(20, 20, 41, 41);
    block.Morph(3, false, 100, 100);
    assert(block.Kind() == SelectionKind::Mask);
    assert(block.Bounds().x0 == 17 && block.Bounds().x1 == 44);
    assert(block.IsSelected(17, 17) && !block.IsSelected(16, 17));
    block.Morph(-3, false, 100, 100);
    assert(block.Bounds().x0 == 20 && block.Bounds().x1 == 41);
    assert(block.IsSelected(20, 20) && !block.IsSelected(19, 20));

    // Máscara, canto redondo (elemento em disco): a quina do quadrado fica de fora.
    Selection disk = MakeBlockMask(20, 20, 41, 41);
    disk.Morph(5, true, 100, 100);
    assert(disk.Bounds().x0 == 15 && disk.Bounds().y0 == 15 && disk.Bounds().x1 == 46);
    assert(disk.IsSelected(15, 20) && disk.IsSelected(15, 25));
    assert(!disk.IsSelected(15, 15));   // (raiz de 50 > 5)
    disk.Morph(-5, true, 100, 100);
    assert(disk.Bounds().x0 == 20 && disk.Bounds().x1 == 41);
    assert(disk.IsSelected(20, 20) && !disk.IsSelected(19, 20));

    // Encolher máscara que toca o canvas: a borda do canvas conta como fora da seleção.
    Selection full = MakeBlockMask(0, 0, 100, 100);
    full.Morph(-2, false, 100, 100);
    assert(full.Bounds().x0 == 2 && full.Bounds().y0 == 2 && full.Bounds().x1 == 98 && full.Bounds().y1 == 98);
}

static void TestSelectionMorphHistory() {
    std::cout << "[Test 9] Expandir/Encolher é um passo de desfazer da seleção..." << std::endl;
    Canvas canvas(100, 100);
    HistoryManager history;
    canvas.GetSelection().SelectRect(RectI(20, 20, 60, 60));
    const Selection before = canvas.GetSelection().SharedSnapshot();
    canvas.GetSelection().Morph(5, false, 100, 100);
    history.RecordSelection(before, canvas.GetSelection().SharedSnapshot(), "Expandir Seleção");
    assert(canvas.GetSelection().Bounds().x0 == 15 && canvas.GetSelection().Bounds().x1 == 65);
    assert(history.Undo(canvas));
    assert(canvas.GetSelection().Bounds().x0 == 20 && canvas.GetSelection().Bounds().x1 == 60);
    assert(history.Redo(canvas));
    assert(canvas.GetSelection().Bounds().x0 == 15 && canvas.GetSelection().Bounds().x1 == 65);
}

int main(int, char**) {
    std::cout << "=== Teste de Varinha Mágica e Desfazer de Recorte ===" << std::endl;
    TestWandEmptyCanvas();
    TestWandWithObstacle();
    TestCropHistoryUndoRedo();
    TestSelectionSameState();
    TestSelectionHistoryUndoRedo();
    TestCropRestoresSelection();
    TestResizeRestoresSelection();
    TestSelectionMorphShapes();
    TestSelectionMorphHistory();
    std::cout << "TODOS OS TESTES DE VARINHA E RECORTE PASSARAM COM SUCESSO!" << std::endl;
    return 0;
}
