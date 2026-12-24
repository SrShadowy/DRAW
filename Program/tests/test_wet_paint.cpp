// F21h (ADR 002) — tinta molhada entre traços. O plano de umidade da camada guarda quanto de tinta
// molhada há em cada pixel e em que passo do relógio ela seca; o relógio anda um passo por traço
// confirmado. Desligado, nenhum plano é criado (o traço de antes). Ligado, o pincel pega a tinta
// molhada por inteiro e a seca só na proporção `dry_pickup`. O plano anda junto no desfazer, no
// cancelamento da transação, no mover e na cópia da camada.
#include "brush/brush_engine.hpp"
#include "core/history/document_transaction.hpp"
#include "core/history/history_manager.hpp"
#include "core/effects/wet_paint.hpp"
#include "core/effects/wet_paint_dry.hpp"
#include "io/draw_io.hpp"
#include "io/draw_format.hpp"
#include "tools/move_tool.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

const Color32 kRed(220, 20, 20, 255);
const Color32 kBlue(20, 60, 200, 255);
constexpr int kCanvasSide = 320;
constexpr int kWetStrokes = 8;   // no traço seguinte ainda cheia (8 - 1 > kWetFadeStrokes)

Canvas MakeCanvas() {
    Canvas canvas(kCanvasSide, kCanvasSide, 300.0);
    canvas.AddLayer("Camada 1", LayerType::Raster);
    return canvas;
}

BrushParams WetParams(BrushPaintMode mode) {
    BrushParams p;
    p.mode = mode;
    p.size = 60.0;
    p.hardness = 1.0;
    p.density = 1.0;
    p.spacing = 0.1;
    p.color_blending = 0.9;
    p.persistence = 0.5;
    p.dilution = 0.0;
    p.wet_paint = true;
    p.wet_strokes = kWetStrokes;
    p.dry_pickup = 0.0;
    return p;
}

// Um traço reto confirmado como a tela faz (CanvasStrokeHandler::CommitStrokeTransaction):
// transação, adoção dos ladrilhos de antes (cor e umidade) e Commit. O relógio anda no EndStroke.
void CommitStroke(Canvas& canvas, HistoryManager& history, const BrushParams& params, Color32 color,
                  Vec2 from, Vec2 to) {
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    DocumentTransaction tx(canvas, history, "Traço");
    engine.BeginStroke(canvas, StrokePoint(from, 1.0));
    constexpr int kSteps = 40;
    for (int i = 1; i <= kSteps; ++i) {
        const double t = static_cast<double>(i) / kSteps;
        engine.UpdateStroke(canvas, StrokePoint(from + (to - from) * t, 1.0));
    }
    engine.EndStroke(canvas);
    const int id = canvas.ActiveLayer()->Id();
    tx.AdoptOldTiles(id, engine.StrokeOldTiles());
    tx.AdoptOldWetTiles(id, engine.StrokeOldWetTiles());
    tx.Commit();
}

// Hash de uma grade inteira, ladrilho a ladrilho (sem GetPixel por pixel).
uint64_t GridPixelHash(const SparseGrid& grid) {
    constexpr uint64_t kOffset = 1469598103934665603ULL;
    constexpr uint64_t kPrime = 1099511628211ULL;
    uint64_t h = kOffset;
    std::vector<std::pair<uint64_t, const Tile*>> tiles;
    grid.ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& t) {
        tiles.emplace_back(SparseGrid::MakeKey(tx, ty), &t);
    });
    std::sort(tiles.begin(), tiles.end());
    for (const auto& [key, tile] : tiles) {
        h = (h ^ key) * kPrime;
        const Color32* data = tile->Data();
        for (int i = 0; i < Tile::SIZE * Tile::SIZE; ++i) {
            const uint64_t v = (uint64_t(data[i].r) << 24) | (uint64_t(data[i].g) << 16) |
                               (uint64_t(data[i].b) << 8) | data[i].a;
            h = (h ^ v) * kPrime;
        }
    }
    return h;
}

double MeanRed(const Canvas& canvas, int x0, int x1, int y) {
    const SparseGrid& grid = canvas.ActiveLayer()->Grid();
    double sum = 0.0;
    for (int x = x0; x < x1; ++x) {
        sum += grid.GetPixel(x, y).r;
    }
    return sum / static_cast<double>(x1 - x0);
}

void TestCellEncoding() {
    std::cout << "[Teste 1] célula: quantidade em a, dry_at em rgb, umidade cai nos últimos traços" << std::endl;
    const Color32 cell = MakeWetCell(255, 10);
    assert(WetDryAt(cell) == 10 && cell.a == 255);
    assert(WetnessAt(cell, 0) == 1.0);
    assert(WetnessAt(cell, 6) == 1.0);                     // kWetFadeStrokes = 4 antes de secar
    assert(std::abs(WetnessAt(cell, 8) - 0.5) < 1e-12);
    assert(WetnessAt(cell, 10) == 0.0 && !IsWetCell(cell, 10));
    assert(WetDryAt(MakeWetCell(1, kWetClockMax + 5)) == kWetClockMax);
    assert(WetnessAt(Color32::Transparent(), 0) == 0.0);
    const WetPickup off;
    assert(!off.Active() && off.FactorAt(3, 4) == 1.0);
}

void TestOffCreatesNothing() {
    std::cout << "[Teste 2] desligado: nenhum plano de umidade" << std::endl;
    assert(!BrushParams{}.wet_paint);
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    BrushParams p = WetParams(BrushPaintMode::Brush);
    p.wet_paint = false;
    CommitStroke(canvas, history, p, kRed, Vec2(40, 100), Vec2(280, 100));
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() > 0);
    assert(canvas.ActiveLayer()->WetGrid().ActiveTileCount() == 0);
    assert(canvas.WetClock() == 1);
}

void TestDepositUndoRedo() {
    std::cout << "[Teste 3] deposita, desfaz e refaz o plano com a cor; o relógio não recua" << std::endl;
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    CommitStroke(canvas, history, WetParams(BrushPaintMode::Color), kRed, Vec2(40, 100), Vec2(280, 100));
    const Layer& layer = *canvas.ActiveLayer();
    const Color32 cell = layer.WetGrid().GetPixel(160, 100);
    assert(cell.a == 255 && WetDryAt(cell) == static_cast<uint32_t>(kWetStrokes));
    assert(layer.WetGrid().GetPixel(160, 200).a == 0);
    const uint64_t wet_hash = GridPixelHash(layer.WetGrid());
    assert(canvas.WetClock() == 1);

    assert(history.Undo(canvas));
    assert(canvas.ActiveLayer()->WetGrid().ActiveTileCount() == 0);
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 0);
    assert(canvas.WetClock() == 1);
    assert(history.Redo(canvas));
    assert(GridPixelHash(canvas.ActiveLayer()->WetGrid()) == wet_hash);
}

void TestRollbackRestoresWet() {
    std::cout << "[Teste 4] cancelar a transação devolve o plano de umidade" << std::endl;
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    Layer& layer = *canvas.ActiveLayer();
    {
        DocumentTransaction tx(canvas, history, "Secar");
        const uint64_t key = SparseGrid::MakeKey(0, 0);
        tx.TouchWetTile(layer.Id(), key);
        layer.WetGrid().GetOrCreateTile(0, 0)->SetPixel(1, 1, MakeWetCell(200, 5));
        tx.Rollback();
    }
    assert(layer.WetGrid().ActiveTileCount() == 0);
    {
        DocumentTransaction tx(canvas, history, "Molhar");
        tx.TouchWetTile(layer.Id(), SparseGrid::MakeKey(0, 0));
        layer.WetGrid().GetOrCreateTile(0, 0)->SetPixel(1, 1, MakeWetCell(200, 5));
        tx.Commit();
    }
    assert(history.CanUndo());   // só umidade também vira um passo do desfazer
    assert(history.Undo(canvas));
    assert(layer.WetGrid().ActiveTileCount() == 0);
}

// Duas passadas: vermelho, depois azul por cima. Com a vermelha molhada o azul pega vermelho; seca
// (relógio adiantado) e `dry_pickup` 0, o azul sai puro.
//  - pincel (dinâmica de uma cor): amostra o centro do carimbo, que o carimbo anterior já pintou de
//    azul, então a pega aparece no começo do traço, sobre a faixa vermelha horizontal;
//  - patch (carry_ink): o azul cruza uma faixa vermelha vertical e leva o vermelho para depois dela.
constexpr int kPickupRow = 160;
double BlueOverRed(BrushPaintMode mode, bool carry_ink, bool red_dry) {
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    BrushParams red = WetParams(BrushPaintMode::Color);
    if (carry_ink) {
        CommitStroke(canvas, history, red, kRed, Vec2(160, 20), Vec2(160, 300));
    } else {
        CommitStroke(canvas, history, red, kRed, Vec2(20, kPickupRow), Vec2(300, kPickupRow));
    }
    if (red_dry) {
        canvas.SetWetClock(canvas.WetClock() + kWetStrokes);
    }
    BrushParams blue = WetParams(mode);
    blue.carry_ink = carry_ink;
    if (carry_ink) {
        // Gasta devagar e não recarrega: o vermelho sai da faixa. A densidade parcial vela o vermelho
        // seco, e o pixel velado é tinta nova deste traço (molhada): mesmo seco sobra um pouco.
        blue.persistence = 0.9;
        blue.ink_charge = 0.0;
        blue.density = 0.6;
    }
    CommitStroke(canvas, history, blue, kBlue, Vec2(60, kPickupRow), Vec2(290, kPickupRow));
    return carry_ink ? MeanRed(canvas, 200, 250, kPickupRow) : MeanRed(canvas, 60, 100, kPickupRow);
}

void TestPickupFollowsWetness() {
    std::cout << "[Teste 5] pega a tinta molhada; seca com dry_pickup 0 pega menos (pincel: nada)" << std::endl;
    const double wet_brush = BlueOverRed(BrushPaintMode::Brush, false, false);
    const double dry_brush = BlueOverRed(BrushPaintMode::Brush, false, true);
    std::cout << "  pincel: vermelho médio molhado " << wet_brush << ", seco " << dry_brush << std::endl;
    assert(dry_brush <= kBlue.r + 1);
    assert(wet_brush > dry_brush + 5);

    const double wet_patch = BlueOverRed(BrushPaintMode::Color, true, false);
    const double dry_patch = BlueOverRed(BrushPaintMode::Color, true, true);
    std::cout << "  patch: vermelho médio molhado " << wet_patch << ", seco " << dry_patch << std::endl;
    assert(wet_patch > dry_patch + 5);
}

void TestDryPickupOneIsTheOldStroke() {
    std::cout << "[Teste 6] dry_pickup 1: a pega não depende da umidade (= desligado)" << std::endl;
    auto paint = [](bool wet_paint) {
        Canvas canvas = MakeCanvas();
        HistoryManager history;
        BrushParams red = WetParams(BrushPaintMode::Color);
        red.wet_paint = false;
        CommitStroke(canvas, history, red, kRed, Vec2(20, 160), Vec2(300, 160));
        BrushParams blue = WetParams(BrushPaintMode::Brush);
        blue.wet_paint = wet_paint;
        blue.dry_pickup = 1.0;
        CommitStroke(canvas, history, blue, kBlue, Vec2(60, 160), Vec2(260, 160));
        return GridPixelHash(canvas.ActiveLayer()->Grid());
    };
    assert(paint(true) == paint(false));
}

void TestMoveAndCloneCarryWet() {
    std::cout << "[Teste 7] mover e copiar a camada levam a umidade" << std::endl;
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    CommitStroke(canvas, history, WetParams(BrushPaintMode::Color), kRed, Vec2(40, 100), Vec2(280, 100));
    const std::shared_ptr<Layer> copy = canvas.ActiveLayer()->Clone();
    assert(GridPixelHash(copy->WetGrid()) == GridPixelHash(canvas.ActiveLayer()->WetGrid()));

    std::vector<std::pair<int32_t, int32_t>> dirty;
    assert(MoveTool::Nudge(canvas, history, 0, 50, dirty));
    assert(canvas.ActiveLayer()->WetGrid().GetPixel(160, 150).a == 255);
    assert(canvas.ActiveLayer()->WetGrid().GetPixel(160, 100).a == 0);

    // O mesmo passo de desfazer leva a tinta e a umidade: pelas setas e pelo arraste.
    const auto hashes = [&canvas]() {
        const Layer& layer = *canvas.ActiveLayer();
        return std::pair(GridPixelHash(layer.Grid()), GridPixelHash(layer.WetGrid()));
    };
    const auto original = std::pair(GridPixelHash(copy->Grid()), GridPixelHash(copy->WetGrid()));
    const auto nudged = hashes();
    assert(history.Undo(canvas));
    assert(hashes() == original);
    assert(history.Redo(canvas));
    assert(hashes() == nudged);

    MoveTool tool;
    assert(tool.MousePress(canvas, Vec2(100, 100)));
    assert(tool.MouseMove(canvas, Vec2(37, 81), dirty));
    assert(tool.MouseRelease(canvas, history, dirty));
    const auto dragged = hashes();
    assert(dragged.second != nudged.second);
    assert(history.Undo(canvas));
    assert(hashes() == nudged);
    assert(history.Redo(canvas));
    assert(hashes() == dragged);
}

void TestFileRoundTrip() {
    std::cout << "[Teste 8] .draw: umidade e relógio vão e voltam; seco = arquivo de antes" << std::endl;
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    CommitStroke(canvas, history, WetParams(BrushPaintMode::Color), kRed, Vec2(40, 100), Vec2(280, 100));
    CommitStroke(canvas, history, WetParams(BrushPaintMode::Color), kBlue, Vec2(160, 20), Vec2(160, 300));
    std::vector<uint8_t> bytes;
    assert(DrawIO::SaveToBuffer(canvas, bytes) == Status::Success);

    Canvas loaded;
    assert(DrawIO::LoadFromBuffer(bytes.data(), bytes.size(), loaded) == Status::Success);
    assert(loaded.WetClock() == canvas.WetClock());
    assert(GridPixelHash(loaded.ActiveLayer()->WetGrid()) == GridPixelHash(canvas.ActiveLayer()->WetGrid()));
    assert(GridPixelHash(loaded.ActiveLayer()->Grid()) == GridPixelHash(canvas.ActiveLayer()->Grid()));

    // Sem Linework, o apêndice de umidade vem depois de um apêndice Linework vazio: é o que deixa o
    // leitor de antes abrir o arquivo (ele tolera bytes depois de um apêndice Linework válido).
    const auto linework_at = std::search(bytes.begin(), bytes.end(), DRAW_LINEWORK_MAGIC,
                                         DRAW_LINEWORK_MAGIC + sizeof(DRAW_LINEWORK_MAGIC));
    const auto wet_at = std::search(bytes.begin(), bytes.end(), DRAW_WET_MAGIC, DRAW_WET_MAGIC + sizeof(DRAW_WET_MAGIC));
    assert(linework_at != bytes.end() && wet_at == linework_at + sizeof(DrawLineworkChunkHeader));
    DrawLineworkChunkHeader empty{};
    std::memcpy(&empty, &*linework_at, sizeof(empty));
    assert(empty.layer_count == 0 && empty.total_bytes == sizeof(DrawLineworkChunkHeader));

    // Tudo seco (relógio adiantado): nada de apêndice, o arquivo é o de uma camada sem umidade.
    canvas.SetWetClock(canvas.WetClock() + kWetStrokes);
    std::vector<uint8_t> dry_bytes;
    assert(DrawIO::SaveToBuffer(canvas, dry_bytes) == Status::Success);
    canvas.ActiveLayer()->WetGrid().Clear();
    std::vector<uint8_t> plain_bytes;
    assert(DrawIO::SaveToBuffer(canvas, plain_bytes) == Status::Success);
    assert(dry_bytes == plain_bytes);

    // Cauda estranha depois do Linework vazio (outra versão do apêndice): abre, seco.
    std::vector<uint8_t> odd = bytes;
    odd[static_cast<size_t>(wet_at - bytes.begin()) + sizeof(DRAW_WET_MAGIC)] = 0xEE;   // versão
    Canvas odd_loaded;
    assert(DrawIO::LoadFromBuffer(odd.data(), odd.size(), odd_loaded) == Status::Success);
    assert(odd_loaded.ActiveLayer()->WetGrid().ActiveTileCount() == 0);
}

void TestDryAction() {
    std::cout << "[Teste 9] Secar camada / tudo: um passo do desfazer; a cor não muda" << std::endl;
    Canvas canvas = MakeCanvas();
    HistoryManager history;
    CommitStroke(canvas, history, WetParams(BrushPaintMode::Color), kRed, Vec2(40, 100), Vec2(280, 100));
    const int id = canvas.ActiveLayer()->Id();
    const uint64_t color_hash = GridPixelHash(canvas.ActiveLayer()->Grid());
    const uint64_t wet_hash = GridPixelHash(canvas.ActiveLayer()->WetGrid());
    assert(HasWetPaint(canvas, id) && HasWetPaint(canvas, kDryAllLayers));
    assert(!HasWetPaint(canvas, id + 1000));

    assert(DryWetPaint(canvas, history, id));
    assert(canvas.ActiveLayer()->WetGrid().ActiveTileCount() == 0 && !HasWetPaint(canvas, kDryAllLayers));
    assert(GridPixelHash(canvas.ActiveLayer()->Grid()) == color_hash);
    assert(!DryWetPaint(canvas, history, kDryAllLayers));   // nada mais a secar: sem passo novo
    assert(history.Undo(canvas));
    assert(GridPixelHash(canvas.ActiveLayer()->WetGrid()) == wet_hash);
    assert(history.Redo(canvas));
    assert(canvas.ActiveLayer()->WetGrid().ActiveTileCount() == 0);

    // Secar com o tempo: depois de `wet_strokes` traços a camada não tem mais tinta molhada.
    assert(history.Undo(canvas));
    canvas.SetWetClock(canvas.WetClock() + kWetStrokes);
    assert(!HasWetPaint(canvas, id));
}

} // namespace

int main(int /*argc*/, char** /*argv*/) {
    TestCellEncoding();
    TestOffCreatesNothing();
    TestDepositUndoRedo();
    TestRollbackRestoresWet();
    TestPickupFollowsWetness();
    TestDryPickupOneIsTheOldStroke();
    TestMoveAndCloneCarryWet();
    TestFileRoundTrip();
    TestDryAction();
    std::cout << "OK" << std::endl;
    return 0;
}
