#include "../src/core/canvas/canvas.hpp"
#include "../src/core/tiles/sparse_grid.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/selection/selection.hpp"
#include "../src/tools/move_tool.hpp"
#include <cassert>
#include <iostream>

using namespace Draw;

void TestSparseGridTranslatedAligned() {
    std::cout << "[Teste 1] SparseGrid::Translated alinhado a 256px..." << std::endl;
    SparseGrid grid;
    grid.SetPixel(10, 20, Color32(255, 0, 0, 255));
    grid.SetPixel(250, 250, Color32(0, 255, 0, 255));

    SparseGrid shifted = grid.Translated(256, 512);
    assert(shifted.GetPixel(10, 20).a == 0);
    assert(shifted.GetPixel(10 + 256, 20 + 512) == Color32(255, 0, 0, 255));
    assert(shifted.GetPixel(250 + 256, 250 + 512) == Color32(0, 255, 0, 255));
    std::cout << "  -> OK!" << std::endl;
}

void TestSparseGridTranslatedArbitrary() {
    std::cout << "[Teste 2] SparseGrid::Translated deslocamento arbitrário e transbordo de tile..." << std::endl;
    SparseGrid grid;
    // Pixels próximos à borda do tile (250, 250) que irão cruzar para os tiles adjacentes
    grid.SetPixel(100, 100, Color32(10, 20, 30, 255));
    grid.SetPixel(250, 250, Color32(40, 50, 60, 255));

    int dx = 35;
    int dy = 45;
    SparseGrid shifted = grid.Translated(dx, dy);

    assert(shifted.GetPixel(100, 100).a == 0);
    assert(shifted.GetPixel(100 + dx, 100 + dy) == Color32(10, 20, 30, 255));
    // 250 + 35 = 285 (cai no tile 1)
    // 250 + 45 = 295 (cai no tile 1)
    assert(shifted.GetPixel(250 + dx, 250 + dy) == Color32(40, 50, 60, 255));

    RectI b_orig = grid.ContentBounds();
    RectI b_shift = shifted.ContentBounds();
    assert(b_shift.x0 == b_orig.x0 + dx);
    assert(b_shift.y0 == b_orig.y0 + dy);
    assert(b_shift.x1 == b_orig.x1 + dx);
    assert(b_shift.y1 == b_orig.y1 + dy);
    std::cout << "  -> OK!" << std::endl;
}

void TestSparseGridNegativeCoordinates() {
    std::cout << "[Teste 3] SparseGrid::Translated para coordenadas negativas e volta..." << std::endl;
    SparseGrid grid;
    grid.SetPixel(50, 50, Color32(100, 150, 200, 255));

    // Move para fora à esquerda/cima (coordenadas negativas)
    SparseGrid negative_shifted = grid.Translated(-200, -300);
    assert(negative_shifted.GetPixel(50 - 200, 50 - 300) == Color32(100, 150, 200, 255));
    assert(negative_shifted.GetPixel(50, 50).a == 0);

    // Desloca de volta à posição original
    SparseGrid restored = negative_shifted.Translated(200, 300);
    assert(restored.GetPixel(50, 50) == Color32(100, 150, 200, 255));
    std::cout << "  -> OK!" << std::endl;
}

void TestMoveToolInteractiveUndoRedo() {
    std::cout << "[Teste 4] MoveTool interação, arrasto e histórico (Undo/Redo)..." << std::endl;
    Canvas canvas(400, 400);
    HistoryManager history;

    Layer* l = canvas.ActiveLayer();
    assert(l != nullptr);
    l->Grid().SetPixel(80, 80, Color32(255, 128, 0, 255));
    l->Grid().SetPixel(120, 120, Color32(0, 128, 255, 255));

    MoveTool tool;
    assert(tool.MousePress(canvas, Vec2(100, 100)));
    assert(tool.IsActive());

    std::vector<std::pair<int32_t, int32_t>> dirty;
    assert(tool.MouseMove(canvas, Vec2(130, 150), dirty)); // dx=30, dy=50
    assert(!dirty.empty());

    assert(l->Grid().GetPixel(80, 80).a == 0);
    assert(l->Grid().GetPixel(80 + 30, 80 + 50) == Color32(255, 128, 0, 255));
    assert(l->Grid().GetPixel(120 + 30, 120 + 50) == Color32(0, 128, 255, 255));

    // Release grava no histórico
    assert(tool.MouseRelease(canvas, history, dirty));
    assert(!tool.IsActive());
    assert(history.CanUndo());

    // Undo restaura posição original
    assert(history.Undo(canvas));
    assert(l->Grid().GetPixel(80, 80) == Color32(255, 128, 0, 255));
    assert(l->Grid().GetPixel(120, 120) == Color32(0, 128, 255, 255));
    assert(l->Grid().GetPixel(110, 130).a == 0);

    // Redo re-aplica a movimentação
    assert(history.Redo(canvas));
    assert(l->Grid().GetPixel(80 + 30, 80 + 50) == Color32(255, 128, 0, 255));
    assert(l->Grid().GetPixel(120 + 30, 120 + 50) == Color32(0, 128, 255, 255));
    std::cout << "  -> OK!" << std::endl;
}

void TestMoveToolNudge() {
    std::cout << "[Teste 5] MoveTool::Nudge (ajuste fino 1px)..." << std::endl;
    Canvas canvas(300, 300);
    HistoryManager history;
    Layer* l = canvas.ActiveLayer();
    l->Grid().SetPixel(50, 50, Color32(200, 100, 50, 255));

    std::vector<std::pair<int32_t, int32_t>> dirty;
    assert(MoveTool::Nudge(canvas, history, 1, 0, dirty));
    assert(l->Grid().GetPixel(51, 50) == Color32(200, 100, 50, 255));
    assert(l->Grid().GetPixel(50, 50).a == 0);

    assert(history.CanUndo());
    assert(history.Undo(canvas));
    assert(l->Grid().GetPixel(50, 50) == Color32(200, 100, 50, 255));
    std::cout << "  -> OK!" << std::endl;
}

void TestMoveSelectionUndoRedo() {
    std::cout << "[Teste 6] Mover camada + seleção volta tudo no mesmo passo..." << std::endl;
    Canvas canvas(300, 300);
    HistoryManager history;
    Layer* l = canvas.ActiveLayer();
    l->Grid().SetPixel(50, 50, Color32(200, 100, 50, 255));
    canvas.GetSelection().SelectRect(RectI(40, 40, 70, 70));

    MoveTool tool;
    std::vector<std::pair<int32_t, int32_t>> dirty;
    assert(tool.MousePress(canvas, Vec2(50, 50)));
    assert(tool.MouseMove(canvas, Vec2(60, 55), dirty));   // dx=10, dy=5
    assert(tool.MouseRelease(canvas, history, dirty));
    assert(canvas.GetSelection().Bounds().x0 == 50 && canvas.GetSelection().Bounds().y0 == 45);
    assert(l->Grid().GetPixel(60, 55).a == 255);

    assert(history.Undo(canvas));
    assert(canvas.GetSelection().Bounds().x0 == 40 && canvas.GetSelection().Bounds().y0 == 40);
    assert(l->Grid().GetPixel(50, 50).a == 255);
    assert(l->Grid().GetPixel(60, 55).a == 0);

    assert(history.Redo(canvas));
    assert(canvas.GetSelection().Bounds().x0 == 50 && canvas.GetSelection().Bounds().y0 == 45);
    assert(l->Grid().GetPixel(60, 55).a == 255);
    std::cout << "  -> OK!" << std::endl;
}

void TestSelectionTranslate() {
    std::cout << "[Teste 7] Selection::Translate..." << std::endl;
    Selection sel;
    sel.SelectRect(RectI(10, 20, 60, 80));
    assert(sel.HasSelection());

    sel.Translate(15, 25);
    const RectI& b = sel.Bounds();
    assert(b.x0 == 25);
    assert(b.y0 == 45);
    assert(b.x1 == 75);
    assert(b.y1 == 105);
    std::cout << "  -> OK!" << std::endl;
}

int main(int, char**) {
    std::cout << "=== Executando Suíte de Testes da Ferramenta de Mover ===" << std::endl;
    TestSparseGridTranslatedAligned();
    TestSparseGridTranslatedArbitrary();
    TestSparseGridNegativeCoordinates();
    TestMoveToolInteractiveUndoRedo();
    TestMoveToolNudge();
    TestMoveSelectionUndoRedo();
    TestSelectionTranslate();
    std::cout << "=== Todos os 7 testes da Ferramenta de Mover PASSARAM com sucesso! ===" << std::endl;
    return 0;
}
