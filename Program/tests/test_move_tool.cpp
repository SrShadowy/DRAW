#include "../src/core/canvas/canvas.hpp"
#include "../src/core/tiles/sparse_grid.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/selection/selection.hpp"
#include "../src/tools/move_tool.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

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

// A translação monta cada ladrilho de destino direto das origens, sem zerar antes: buraco entre
// ladrilhos, borda vazia e deslocamento negativo têm de sair iguais ao pixel a pixel. O número de
// ladrilhos passa do limite que liga as threads.
void TestSparseGridTranslatedMatchesPixels() {
    std::cout << "[Teste 2b] Translated igual ao deslocamento pixel a pixel..." << std::endl;
    constexpr int kTiles = 8;
    constexpr int kSide = kTiles * Tile::SIZE;
    constexpr int kReach = 2 * Tile::SIZE;   // folga maior que os deslocamentos
    SparseGrid grid;
    for (int ty = 0; ty < kTiles; ++ty) {
        for (int tx = 0; tx < kTiles; ++tx) {
            if ((tx + ty) % 5 == 4) {
                continue;   // buraco: destino com menos de quatro origens
            }
            Color32* data = grid.GetOrCreateTile(tx, ty)->Data();
            const int from = tx == kTiles - 1 ? Tile::SIZE / 2 : 0;   // coluna da borda meio vazia
            for (int i = 0; i < static_cast<int>(Tile::PIXEL_COUNT); ++i) {
                if (i % Tile::SIZE >= from) {
                    data[i] = Color32(uint8_t(i), uint8_t(i >> 8), uint8_t(tx * 16 + ty), 255);
                }
            }
        }
    }
    const std::pair<int, int> offsets[] = {{35, 45}, {-3, 7}, {-300, -1}, {256, 5}, {-9, -256}, {200, 0}};
    for (const auto& [dx, dy] : offsets) {
        // Duas vezes: a segunda usa buffers da reserva, com os pixels de antes.
        for (int round = 0; round < 2; ++round) {
            const SparseGrid shifted = grid.Translated(dx, dy);
            for (int y = -kReach; y < kSide + kReach; y += 3) {
                for (int x = -kReach; x < kSide + kReach; ++x) {
                    assert(shifted.GetPixel(x, y) == grid.GetPixel(x - dx, y - dy));
                }
            }
            for (const auto& [key, tile] : shifted.Tiles()) {
                assert(!tile->IsCompletelyTransparent());
            }
        }
    }
    std::cout << "  -> OK!" << std::endl;
}

// Vários movimentos anotados viram um deslocamento só, o do último.
void TestRequestedMoveAppliesLast() {
    std::cout << "[Teste 4b] MoveTool no ritmo da tela: vale a ultima posicao..." << std::endl;
    Canvas canvas(400, 400);
    HistoryManager history;
    Layer* l = canvas.ActiveLayer();
    const Color32 ink(255, 128, 0, 255);
    l->Grid().SetPixel(80, 80, ink);
    MoveTool tool;
    std::vector<std::pair<int32_t, int32_t>> dirty;
    assert(tool.MousePress(canvas, Vec2(100, 100)));
    assert(tool.RequestMove(Vec2(110, 100)));
    assert(tool.RequestMove(Vec2(130, 150)));
    assert(!tool.RequestMove(Vec2(130, 150)));
    assert(l->Grid().GetPixel(80, 80) == ink);   // ainda não andou
    assert(tool.ApplyRequestedMove(canvas, dirty));
    assert(!tool.ApplyRequestedMove(canvas, dirty));
    assert(l->Grid().GetPixel(110, 130) == ink);

    assert(tool.RequestMove(Vec2(100, 100)));    // volta ao ponto de partida
    assert(tool.ApplyRequestedMove(canvas, dirty));
    assert(l->Grid().GetPixel(80, 80) == ink);
    assert(!tool.MouseRelease(canvas, history, dirty));
    assert(!history.CanUndo());

    assert(tool.MousePress(canvas, Vec2(100, 100)));
    assert(tool.RequestMove(Vec2(120, 100)));
    tool.Cancel(canvas, dirty);                  // o que faltava é descartado
    assert(l->Grid().GetPixel(80, 80) == ink);
    assert(!tool.ApplyRequestedMove(canvas, dirty));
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

// F36a — toques seguidos são um passo só; o que acontece no meio fecha o passo.
void TestNudgeRunIsOneStep() {
    std::cout << "[Teste 5b] Toques seguidos de seta: um passo de desfazer..." << std::endl;
    constexpr int kTouches = 300;   // três vezes o limite de passos
    const Color32 ink(200, 100, 50, 255);
    Canvas canvas(700, 300);
    Layer* a = canvas.ActiveLayer();
    a->Grid().SetPixel(50, 50, ink);
    a->EnableMask();
    a->MaskGrid().SetPixel(52, 50, Color32(0, 0, 0, 90));
    a->WetGrid().SetPixel(50, 50, Color32(1, 2, 3, 200));
    Layer* b = canvas.AddLayer("B", LayerType::Raster).get();
    b->Grid().SetPixel(10, 250, ink);
    const std::vector<int> both = {a->Id(), b->Id()};
    canvas.GetSelection().SelectRect(RectI(40, 40, 70, 70));

    HistoryManager history;
    history.RecordOpacity(a->Id(), 1.0f, 1.0f);   // faz as vezes da pintura anterior
    std::vector<std::pair<int32_t, int32_t>> dirty;
    for (int i = 0; i < kTouches; ++i) {
        const bool moved = MoveTool::Nudge(canvas, history, 1, 0, dirty, both);
        assert(moved);
    }
    const auto at_shift = [&](int dx) {
        return a->Grid().GetPixel(50 + dx, 50) == ink && b->Grid().GetPixel(10 + dx, 250) == ink &&
               a->MaskGrid().GetPixel(52 + dx, 50).a == 90 && a->WetGrid().GetPixel(50 + dx, 50).a == 200 &&
               canvas.GetSelection().Bounds().x0 == 40 + dx;
    };
    const auto step_bytes = [&]() { return history.CurrentMemoryBytes(); };
    assert(at_shift(kTouches) && history.UndoSteps() == 2 && !history.DroppedOldSteps());
    assert(history.Undo(canvas) && at_shift(0) && a->Grid().GetPixel(50 + kTouches, 50).a == 0);
    // Os ladrilhos pelos quais só se passou não ficam nem na camada nem no passo.
    assert(a->Grid().ActiveTileCount() == 1);
    assert(history.Redo(canvas) && at_shift(kTouches));
    const size_t bytes = step_bytes();
    MoveTool::Nudge(canvas, history, -1, 0, dirty, both);
    assert(history.UndoSteps() == 2 && step_bytes() == bytes);   // a conta de memória não acumula

    // Desfez: o toque seguinte é passo novo, e não mexe no que ainda dá para refazer antes dele.
    assert(history.Undo(canvas) && at_shift(0));
    MoveTool::Nudge(canvas, history, 5, 0, dirty, both);
    assert(history.UndoSteps() == 2 && !history.CanRedo());
    assert(history.Undo(canvas) && at_shift(0));

    // Pixel mudado no meio sem passar pelo histórico (como na sala): passo novo.
    MoveTool::Nudge(canvas, history, 1, 0, dirty, both);
    a->Grid().SetPixel(80, 80, ink);
    MoveTool::Nudge(canvas, history, 1, 0, dirty, both);
    assert(history.UndoSteps() == 3);
    // Outras camadas: passo novo. Arraste não é continuado pela seta.
    MoveTool::Nudge(canvas, history, 1, 0, dirty, {b->Id()});
    assert(history.UndoSteps() == 4);
    MoveTool tool;
    const bool pressed = tool.MousePress(canvas, Vec2(0, 0), {b->Id()});
    assert(pressed);
    tool.MouseMove(canvas, Vec2(4, 0), dirty);
    tool.MouseRelease(canvas, history, dirty);
    MoveTool::Nudge(canvas, history, 1, 0, dirty, {b->Id()});
    assert(history.UndoSteps() == 6);
    // Depois da pausa, passo novo.
    std::this_thread::sleep_for(kOpenStepWindow + std::chrono::milliseconds(50));
    MoveTool::Nudge(canvas, history, 1, 0, dirty, {b->Id()});
    assert(history.UndoSteps() == 7);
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
    TestSparseGridTranslatedMatchesPixels();
    TestRequestedMoveAppliesLast();
    TestSparseGridNegativeCoordinates();
    TestMoveToolInteractiveUndoRedo();
    TestMoveToolNudge();
    TestNudgeRunIsOneStep();
    TestMoveSelectionUndoRedo();
    TestSelectionTranslate();
    std::cout << "=== Todos os 10 testes da Ferramenta de Mover PASSARAM com sucesso! ===" << std::endl;
    return 0;
}
