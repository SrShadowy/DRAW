// F25 — máscara de camada no núcleo, sem tela: o compositor lê a máscara como "quanto esconde";
// criar, criar pela seleção, excluir e aplicar são um passo de desfazer cada; o motor de pincel
// pinta na máscara sem tocar os pixels; a transação do traço devolve a máscara no desfazer; mesclar
// abaixo leva em conta as máscaras das duas camadas; desativar e inverter; máscara no Linework; e o
// recorte da folha leva a máscara.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/core/layers/layer_mask.hpp"
#include "../src/core/linework/linework_model.hpp"
#include "../src/io/draw_io.hpp"
#include "../src/render/renderer.hpp"
#include "canvas_pixel_hash.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int32_t kSide = 256;   // um ladrilho
constexpr Color32 kPaint(200, 60, 40, 255);
constexpr uint8_t kHalfHidden = 128;

void FillRect(SparseGrid& grid, int x0, int y0, int x1, int y1, Color32 color) {
    Tile* tile = grid.GetOrCreateTile(0, 0);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            tile->Data()[static_cast<size_t>(y) * Tile::SIZE + x] = color;
        }
    }
    tile->MarkDirty();
}

// O ladrilho (0, 0) como o canvas o mostra, em alfa direto e sem papel.
std::vector<Color32> Shown(const Canvas& canvas) {
    std::vector<Color32> out(Tile::PIXEL_COUNT);
    std::vector<TileRef> scratch;
    Renderer::ComposeTileStraight(canvas, 0, 0, [](const Layer&) { return true; }, scratch, out.data());
    return out;
}

uint8_t ShownAlpha(const Canvas& canvas, int x, int y) {
    return Shown(canvas)[static_cast<size_t>(y) * Tile::SIZE + x].a;
}

uint64_t ShownHash(const Canvas& canvas) {
    uint64_t h = TestHash::kFnvOffset;
    for (const Color32& c : Shown(canvas)) {
        TestHash::Mix(h, (static_cast<uint64_t>(c.r) << 24) | (static_cast<uint64_t>(c.g) << 16) |
                             (static_cast<uint64_t>(c.b) << 8) | c.a);
    }
    return h;
}

uint64_t MaskHash(const Layer& layer) {
    uint64_t h = TestHash::kFnvOffset;
    const Tile* tile = layer.MaskGrid().GetTile(0, 0);
    TestHash::Mix(h, layer.HasMask() ? 1 : 0);
    if (!tile) {
        return h;
    }
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        TestHash::Mix(h, tile->Data()[i].a);
    }
    return h;
}

// Uma camada pintada de (20,20) a (120,120).
Layer* PaintedLayer(Canvas& canvas) {
    Layer* layer = canvas.GetLayer(0);
    FillRect(layer->Grid(), 20, 20, 120, 120, kPaint);
    return layer;
}

// Teste 1 — o compositor: sem ladrilho de máscara tudo aparece; 255 esconde; valor do meio esconde
// em parte; máscara desligada não conta.
void TestCompositorReadsHiddenAmount() {
    std::cout << "[1] compositor: a mascara guarda quanto esconde..." << std::endl;
    Canvas canvas(kSide, kSide, 300.0);
    Layer* layer = PaintedLayer(canvas);
    const uint64_t plain = ShownHash(canvas);

    layer->EnableMask(true);
    assert(ShownHash(canvas) == plain);   // máscara vazia = tudo à mostra

    FillRect(layer->MaskGrid(), 20, 20, 70, 120, Color32(0, 0, 0, 255));
    FillRect(layer->MaskGrid(), 70, 20, 90, 120, Color32(0, 0, 0, kHalfHidden));
    assert(ShownAlpha(canvas, 40, 60) == 0);                      // escondido
    assert(ShownAlpha(canvas, 80, 60) == 255 - kHalfHidden);      // metade
    assert(ShownAlpha(canvas, 100, 60) == 255);                   // sem máscara ali
    assert(layer->Grid().GetPixel(40, 60).a == 255);              // o pixel continua lá

    layer->EnableMask(false);
    assert(ShownHash(canvas) == plain);
}

// Teste 2 — criar, criar pela seleção, excluir e aplicar: um passo de desfazer cada, ida e volta.
void TestOperationsAreUndoable() {
    std::cout << "[2] criar, pela selecao, excluir e aplicar; desfazer e refazer..." << std::endl;
    Canvas canvas(kSide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = PaintedLayer(canvas);
    const int id = layer->Id();
    const uint64_t plain = ShownHash(canvas);
    const uint64_t pixels = TestHash::HashCanvasPixels(canvas);

    assert(!LayerMaskOps::Remove(canvas, history, id) && !LayerMaskOps::Apply(canvas, history, id));
    assert(LayerMaskOps::Add(canvas, history, id));
    assert(layer->HasMask() && ShownHash(canvas) == plain && history.UndoSteps() == 1);
    assert(!LayerMaskOps::Add(canvas, history, id));   // já tem
    history.Undo(canvas);
    assert(!layer->HasMask());
    history.Redo(canvas);
    assert(layer->HasMask());
    assert(LayerMaskOps::Remove(canvas, history, id) && !layer->HasMask());

    // Pela seleção: o que está fora some, o que está dentro fica.
    assert(!LayerMaskOps::AddFromSelection(canvas, history, id));   // sem seleção
    canvas.GetSelection().SelectRect(RectI(60, 60, 200, 200));
    assert(LayerMaskOps::AddFromSelection(canvas, history, id));
    assert(ShownAlpha(canvas, 30, 30) == 0 && ShownAlpha(canvas, 100, 100) == 255);
    assert(TestHash::HashCanvasPixels(canvas) == pixels);   // nenhum pixel apagado
    const uint64_t masked = ShownHash(canvas);
    const uint64_t mask = MaskHash(*layer);
    const size_t steps = history.UndoSteps();
    history.Undo(canvas);
    assert(!layer->HasMask() && ShownHash(canvas) == plain);
    history.Redo(canvas);
    assert(MaskHash(*layer) == mask && ShownHash(canvas) == masked);

    // Excluir joga a máscara fora; desfazer a traz inteira.
    assert(LayerMaskOps::Remove(canvas, history, id));
    assert(history.UndoSteps() == steps + 1 && ShownHash(canvas) == plain);
    history.Undo(canvas);
    assert(MaskHash(*layer) == mask && ShownHash(canvas) == masked);

    // Aplicar: o canvas fica igual, mas agora os pixels escondidos foram apagados de verdade.
    assert(LayerMaskOps::Apply(canvas, history, id));
    assert(!layer->HasMask() && ShownHash(canvas) == masked);
    assert(layer->Grid().GetPixel(30, 30).a == 0 && layer->Grid().GetPixel(100, 100).a == 255);
    history.Undo(canvas);
    assert(MaskHash(*layer) == mask && TestHash::HashCanvasPixels(canvas) == pixels);
    history.Redo(canvas);
    assert(!layer->HasMask() && ShownHash(canvas) == masked);

    // Camada bloqueada não aceita.
    layer->SetLocked(true);
    assert(!LayerMaskOps::Add(canvas, history, id));
}

void Stroke(BrushEngine& engine, Canvas& canvas, double y) {
    engine.BeginStroke(canvas, StrokePoint(Vec2(30, y), 1.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(70, y), 1.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(110, y), 1.0));
    engine.EndStroke(canvas);
}

// Teste 3 — o pincel na máscara: esconde sem tocar os pixels; a borracha devolve; o desfazer do
// traço devolve a máscara; com o alvo nos pixels o motor não mexe na máscara.
void TestBrushPaintsMask() {
    std::cout << "[3] pincel esconde, borracha devolve; desfazer do traco..." << std::endl;
    Canvas canvas(kSide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = PaintedLayer(canvas);
    const int id = layer->Id();
    assert(LayerMaskOps::Add(canvas, history, id));
    const uint64_t plain = ShownHash(canvas);
    const uint64_t pixels = TestHash::HashCanvasPixels(canvas);
    const uint64_t empty_mask = MaskHash(*layer);

    BrushEngine engine;
    BrushParams pen;
    pen.mode = BrushPaintMode::Color;
    pen.size = 20.0;
    pen.hardness = 1.0;
    engine.SetParams(pen);
    assert(!layer->PaintsOnMask());
    layer->SetMaskPaintTarget(true);
    assert(layer->PaintsOnMask());
    engine.SetPaintsMask(true);

    {
        DocumentTransaction tx(canvas, history, "Traço");
        Stroke(engine, canvas, 60);
        tx.AdoptOldMaskTiles(id, engine.StrokeOldTiles());
        tx.Commit();
    }
    assert(TestHash::HashCanvasPixels(canvas) == pixels);   // os pixels não mudaram
    assert(ShownAlpha(canvas, 70, 60) == 0);                // escondido sob o traço
    assert(ShownAlpha(canvas, 70, 100) == 255);             // longe do traço, à mostra
    const uint64_t hidden = ShownHash(canvas);
    const uint64_t painted_mask = MaskHash(*layer);
    assert(hidden != plain && history.UndoSteps() == 2);

    history.Undo(canvas);
    assert(MaskHash(*layer) == empty_mask && ShownHash(canvas) == plain);
    history.Redo(canvas);
    assert(MaskHash(*layer) == painted_mask && ShownHash(canvas) == hidden);

    // A borracha devolve o que o pincel escondeu.
    BrushParams eraser = pen;
    eraser.mode = BrushPaintMode::Eraser;
    eraser.size = 30.0;
    engine.SetParams(eraser);
    {
        DocumentTransaction tx(canvas, history, "Traço");
        Stroke(engine, canvas, 60);
        tx.AdoptOldMaskTiles(id, engine.StrokeOldTiles());
        tx.Commit();
    }
    assert(ShownAlpha(canvas, 70, 60) == 255);
    assert(TestHash::HashCanvasPixels(canvas) == pixels);

    // Desistir no meio (rollback) devolve a máscara.
    const uint64_t before_rollback = MaskHash(*layer);
    engine.SetParams(pen);
    {
        DocumentTransaction tx(canvas, history, "Traço");
        Stroke(engine, canvas, 90);
        tx.AdoptOldMaskTiles(id, engine.StrokeOldTiles());
        assert(MaskHash(*layer) != before_rollback);
        tx.Rollback();
    }
    assert(MaskHash(*layer) == before_rollback);

    // Alvo nos pixels: o traço pinta a camada e a máscara fica como estava.
    engine.SetPaintsMask(false);
    Stroke(engine, canvas, 150);
    assert(MaskHash(*layer) == before_rollback && TestHash::HashCanvasPixels(canvas) != pixels);
}

// Teste 4 — mesclar abaixo: o resultado é o que as duas camadas mostravam com as máscaras, e a
// camada que sobra não tem máscara.
void TestMergeDownRespectsMasks() {
    std::cout << "[4] mesclar abaixo com mascara nas duas camadas..." << std::endl;
    Canvas canvas(kSide, kSide, 300.0);
    Layer* lower = PaintedLayer(canvas);
    lower->EnableMask(true);
    FillRect(lower->MaskGrid(), 20, 20, 60, 120, Color32(0, 0, 0, 255));

    LayerPtr upper = canvas.AddLayer("Cima", LayerType::Raster);
    FillRect(upper->Grid(), 40, 40, 160, 160, Color32(20, 80, 220, 255));
    upper->EnableMask(true);
    FillRect(upper->MaskGrid(), 100, 40, 160, 160, Color32(0, 0, 0, 255));

    const uint64_t before = ShownHash(canvas);
    assert(ShownAlpha(canvas, 30, 30) == 0);     // só a de baixo, escondida
    assert(ShownAlpha(canvas, 50, 50) == 255);   // a de cima aparece onde a de baixo está escondida
    assert(ShownAlpha(canvas, 130, 130) == 0);   // só a de cima, escondida

    assert(canvas.MergeLayerDown(1) == Status::Success);
    assert(canvas.LayerCount() == 1 && !canvas.GetLayer(0)->HasMask());
    assert(ShownHash(canvas) == before);
}

// Teste 5 — desativar: a camada aparece inteira, a máscara fica guardada, e o desfazer, a cópia, o
// mesclar e o arquivo respeitam o estado.
void TestDeactivate() {
    std::cout << "[5] desativar e ativar; desfazer, copia, mesclar e arquivo..." << std::endl;
    Canvas canvas(kSide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = PaintedLayer(canvas);
    const int id = layer->Id();
    const uint64_t plain = ShownHash(canvas);
    assert(!LayerMaskOps::Deactivate(canvas, history, id));   // sem máscara
    canvas.GetSelection().SelectRect(RectI(60, 60, 200, 200));
    assert(LayerMaskOps::AddFromSelection(canvas, history, id));
    canvas.GetSelection().Clear();
    const uint64_t masked = ShownHash(canvas);
    const uint64_t mask = MaskHash(*layer);
    std::vector<uint8_t> file_active;
    assert(IsOk(DrawIO::SaveToBuffer(canvas, file_active)));

    assert(!LayerMaskOps::Activate(canvas, history, id));   // já está
    assert(LayerMaskOps::Deactivate(canvas, history, id));
    assert(ShownHash(canvas) == plain && MaskHash(*layer) == mask);
    assert(canvas.SampleCompositedPixel(30, 30) == kPaint);
    assert(!layer->Clone()->IsMaskActive());
    history.Undo(canvas);
    assert(ShownHash(canvas) == masked);
    history.Redo(canvas);
    assert(ShownHash(canvas) == plain);

    // Arquivo: o estado volta; o que vem antes do apêndice é o arquivo de sempre.
    std::vector<uint8_t> file_inactive;
    assert(IsOk(DrawIO::SaveToBuffer(canvas, file_inactive)));
    assert(file_inactive.size() > file_active.size());
    assert(std::equal(file_active.begin(), file_active.end(), file_inactive.begin()));
    Canvas reopened(1, 1);
    assert(IsOk(DrawIO::LoadFromBuffer(file_inactive.data(), file_inactive.size(), reopened)));
    assert(reopened.GetLayer(0)->HasMask() && !reopened.GetLayer(0)->IsMaskActive());
    assert(MaskHash(*reopened.GetLayer(0)) == mask && ShownHash(reopened) == plain);
    Canvas truncated(1, 1);
    assert(!IsOk(DrawIO::LoadFromBuffer(file_inactive.data(), file_inactive.size() - 1, truncated)));

    // Uma máscara nova nasce ativa; desfazer até a antiga a devolve desativada.
    assert(LayerMaskOps::Remove(canvas, history, id));
    assert(LayerMaskOps::AddHidingAll(canvas, history, id));
    assert(layer->IsMaskActive() && ShownAlpha(canvas, 100, 100) == 0);
    history.Undo(canvas);
    history.Undo(canvas);
    assert(layer->HasMask() && !layer->IsMaskActive() && MaskHash(*layer) == mask);

    // Mesclar abaixo: a desativada não esconde nada.
    Layer* top = canvas.AddLayer("Cima").get();
    FillRect(top->Grid(), 150, 150, 160, 160, kPaint);
    const uint64_t both = ShownHash(canvas);
    assert(canvas.MergeLayerDown(1) == Status::Success);
    assert(ShownHash(canvas) == both);
}

// Teste 6 — inverter, esconder/mostrar a seleção e selecionar o que aparece, cada um num passo.
void TestEditMask() {
    std::cout << "[6] inverter, selecao na mascara e selecao pela mascara..." << std::endl;
    constexpr int32_t kWide = Tile::SIZE + 44;   // mais de um ladrilho, com sobra fora da folha
    Canvas canvas(kWide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = PaintedLayer(canvas);
    const int id = layer->Id();
    assert(!LayerMaskOps::Invert(canvas, history, id));
    canvas.GetSelection().SelectRect(RectI(60, 60, 280, 200));
    assert(!LayerMaskOps::HideSelection(canvas, history, id));   // sem máscara
    assert(LayerMaskOps::Add(canvas, history, id));

    size_t steps = history.UndoSteps();
    assert(LayerMaskOps::HideSelection(canvas, history, id) && history.UndoSteps() == steps + 1);
    const auto hide = [&](int x, int y) { return static_cast<int>(layer->MaskGrid().GetPixel(x, y).a); };
    assert(hide(60, 60) == 255 && hide(279, 199) == 255 && hide(59, 60) == 0 && hide(280, 100) == 0);

    // O contrário, na folha toda e só nela; duas vezes = o começo.
    assert(LayerMaskOps::Invert(canvas, history, id));
    assert(hide(60, 60) == 0 && hide(59, 60) == 255 && hide(kWide - 1, 0) == 255 && hide(kWide, 0) == 0);
    const Selection shown = LayerMaskOps::ShownSelection(canvas, *layer);
    assert(shown.Bounds().x0 == 60 && shown.Bounds().y0 == 60 && shown.Bounds().x1 == 280 && shown.Bounds().y1 == 200);
    assert(shown.IsSelected(150, 150) && !shown.IsSelected(59, 60));
    history.Undo(canvas);
    assert(hide(60, 60) == 255 && hide(59, 60) == 0);
    history.Redo(canvas);
    assert(LayerMaskOps::Invert(canvas, history, id));
    assert(hide(60, 60) == 255 && hide(59, 60) == 0);

    assert(LayerMaskOps::RevealSelection(canvas, history, id));
    assert(layer->MaskGrid().ActiveTileCount() == 0);   // nada escondido = nenhum ladrilho
    history.Undo(canvas);
    assert(hide(279, 199) == 255);

    layer->MaskGrid().Clear();
    assert(LayerMaskOps::Invert(canvas, history, id));
    assert(!LayerMaskOps::ShownSelection(canvas, *layer).HasSelection());   // tudo escondido
}

} // namespace

// Traço reto horizontal em `y`, de x = 20 a 200.
LineworkStroke StraightLine(double y) {
    constexpr float kWeight = 12.0f;
    LineworkStroke stroke;
    stroke.interpolation = LineworkInterpolation::Linear;
    for (double x : {20.0, 200.0}) {
        ControlNode node;
        node.position = Vec2(x, y);
        node.pressure = 1.0f;
        node.weight = kWeight;
        node.color = kPaint;
        stroke.nodes.push_back(node);
    }
    return stroke;
}

LineworkStrokeId AddLine(Canvas& canvas, HistoryManager& history, int id, double y) {
    DocumentTransaction tx(canvas, history, "Linha");
    const LineworkStrokeId stroke = tx.AddLineworkStroke(id, StraightLine(y));
    tx.Commit();
    assert(stroke != kInvalidStrokeId);
    return stroke;
}

// Teste 7 — Linework: o pincel esconde a linha sem tocar nela; editar os traços não mexe na máscara;
// fora da máscara o pincel segue recusado; unir não existe; arquivo e mesclar levam a máscara.
void TestLineworkMask() {
    std::cout << "[7] mascara numa camada de Linework..." << std::endl;
    constexpr double kLineY = 60;
    Canvas canvas(kSide, kSide, 300.0);
    HistoryManager history;
    Layer* layer = canvas.AddLayer("Linhas", LayerType::VectorLinework).get();
    const int id = layer->Id();
    AddLine(canvas, history, id, kLineY);
    assert(ShownAlpha(canvas, 70, 60) == 255);

    assert(!layer->TakesPaint());
    assert(LayerMaskOps::Add(canvas, history, id));
    layer->SetMaskPaintTarget(true);
    assert(layer->TakesPaint());
    canvas.SetActiveLayerIndex(static_cast<size_t>(canvas.FindLayerIndexById(id)));

    BrushEngine engine;
    BrushParams pen;
    pen.size = 24.0;
    pen.hardness = 1.0;
    pen.stabilizer = StabilizerLevel::Off;
    engine.SetParams(pen);
    engine.SetStabilizerLevel(0);
    engine.SetActiveColor(Color32(0, 0, 0, 255));
    const uint64_t pixels = TestHash::HashCanvasPixels(canvas);
    const uint64_t empty_mask = MaskHash(*layer);
    Stroke(engine, canvas, kLineY);   // alvo nos pixels: os do Linework não aceitam tinta
    assert(TestHash::HashCanvasPixels(canvas) == pixels && MaskHash(*layer) == empty_mask);
    engine.SetPaintsMask(true);
    Stroke(engine, canvas, kLineY);
    assert(TestHash::HashCanvasPixels(canvas) == pixels);
    assert(ShownAlpha(canvas, 70, 60) == 0 && ShownAlpha(canvas, 180, 60) == 255);

    // Um traço novo por cima: a linha é refeita e a máscara continua escondendo o mesmo lugar.
    const uint64_t mask = MaskHash(*layer);
    AddLine(canvas, history, id, kLineY + 4);
    assert(MaskHash(*layer) == mask && ShownAlpha(canvas, 70, 60) == 0);
    history.Undo(canvas);
    assert(MaskHash(*layer) == mask && TestHash::HashCanvasPixels(canvas) == pixels);

    assert(!LayerMaskOps::Apply(canvas, history, id) && layer->HasMask());

    std::vector<uint8_t> bytes;
    assert(IsOk(DrawIO::SaveToBuffer(canvas, bytes)));
    Canvas loaded(1, 1, 300.0);
    assert(IsOk(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), loaded)));
    const Layer* back = loaded.FindLayerById(id);
    assert(back && back->IsLinework() && back->Linework()->Strokes().size() == 1 && MaskHash(*back) == mask);
    assert(ShownHash(loaded) == ShownHash(canvas));

    // Mesclar na camada comum de baixo: some o que a máscara escondia, e o desfazer devolve os traços.
    const uint64_t shown = ShownHash(canvas);
    assert(IsOk(canvas.MergeLayerDown(static_cast<size_t>(canvas.FindLayerIndexById(id)))));
    assert(ShownHash(canvas) == shown);
}

// Teste 8 — recortar a folha leva a máscara junto com o desenho (pixels e traços); redimensionar pelo
// centro também.
void TestCropCarriesMask() {
    std::cout << "[8] recortar e redimensionar levam a mascara..." << std::endl;
    constexpr int kCut = 40;
    for (const bool linework : {false, true}) {
        Canvas canvas(kSide, kSide, 300.0);
        HistoryManager history;
        Layer* layer = canvas.GetLayer(0);
        if (linework) {
            layer = canvas.AddLayer("Linhas", LayerType::VectorLinework).get();
            AddLine(canvas, history, layer->Id(), 100);
        } else {
            FillRect(layer->Grid(), 20, 90, 200, 110, kPaint);
        }
        assert(LayerMaskOps::Add(canvas, history, layer->Id()));
        FillRect(layer->MaskGrid(), 80, 80, 120, 120, Color32(0, 0, 0, 255));
        assert(ShownAlpha(canvas, 100, 100) == 0 && ShownAlpha(canvas, 60, 100) == 255);

        assert(IsOk(canvas.Crop(RectI(kCut, kCut, kSide - kCut, kSide - kCut))));
        assert(ShownAlpha(canvas, 100 - kCut, 100 - kCut) == 0);
        assert(ShownAlpha(canvas, 60 - kCut, 100 - kCut) == 255);
        assert(ShownAlpha(canvas, 125 - kCut, 100 - kCut) == 255);

        assert(IsOk(canvas.ResizeCanvas(kSide, kSide, CanvasAnchor::Center)));   // o mesmo tanto de volta
        assert(ShownAlpha(canvas, 100, 100) == 0 && ShownAlpha(canvas, 60, 100) == 255);
        assert(ShownAlpha(canvas, 125, 100) == 255);
    }
}

int main(int, char**) {
    TestCompositorReadsHiddenAmount();
    TestOperationsAreUndoable();
    TestBrushPaintsMask();
    TestMergeDownRespectsMasks();
    TestDeactivate();
    TestEditMask();
    TestLineworkMask();
    TestCropCarriesMask();

    std::cout << "[PASS] LayerMask: all 8 checks passed." << std::endl;
    return 0;
}
