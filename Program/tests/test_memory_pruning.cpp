#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/history/document_transaction.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/tools/selection_tool.hpp"
#include "../src/io/file_manager.hpp"
#include "../src/ui/qt_bridge/qt_raster_codec.hpp"
#include <QImage>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#endif

using namespace Draw;
namespace fs = std::filesystem;

namespace {

size_t ReadProcessRssKb() {
#if defined(__linux__)
    std::ifstream in("/proc/self/status");
    std::string key;
    while (in >> key) {
        if (key == "VmRSS:") {
            size_t kb = 0;
            in >> kb;
            return kb;
        }
        std::string rest;
        std::getline(in, rest);
    }
#elif defined(_WIN32)
    // Equivalente do VmRSS no Windows: working set do processo.
    constexpr size_t kBytesPerKb = 1024;
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        return static_cast<size_t>(counters.WorkingSetSize) / kBytesPerKb;
    }
#endif
    return 0;
}

void TouchAndFillTiles(Canvas& canvas, int tiles_x, int tiles_y, Color32 color) {
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);
    for (int ty = 0; ty < tiles_y; ++ty) {
        for (int tx = 0; tx < tiles_x; ++tx) {
            Tile* t = layer->Grid().GetOrCreateTile(tx, ty);
            assert(t != nullptr);
            t->Clear(color);
        }
    }
}

void EraseGridWithBrush(Canvas& canvas, BrushEngine& engine, int width_px, int height_px) {
    BrushParams eraser;
    eraser.mode = BrushPaintMode::Eraser;
    eraser.size = 320.0;
    eraser.hardness = 1.0;
    eraser.density = 1.0;
    eraser.spacing = 0.25;
    eraser.min_size_ratio = 1.0;
    eraser.min_density_ratio = 1.0;
    engine.SetParams(eraser);
    engine.SetStabilizerLevel(0);

    double ts = 0.0;
    for (int y = 0; y <= height_px; y += 160) {
        engine.BeginStroke(canvas, StrokePoint(Vec2(0.0, static_cast<double>(y)), 1.0, 0.0, 0.0, ts));
        ts += 8.0;
        for (int x = 160; x <= width_px; x += 160) {
            engine.UpdateStroke(canvas, StrokePoint(Vec2(static_cast<double>(x), static_cast<double>(y)), 1.0, 0.0, 0.0, ts));
            ts += 8.0;
        }
        engine.EndStroke(canvas);
    }
}

void TestEmpty8000CanvasAndRssAfterErase() {
    std::cout << "[Teste 1] Canvas 8000x8000 vazio e retorno de RSS apos apagar 100+ tiles..." << std::endl;

    // Aquece alocador e pool OpenMP para estabilizar baseline
    {
        Canvas warmup(8000, 8000, 300.0);
        TouchAndFillTiles(warmup, 4, 4, Color32(10, 20, 30, 255));
        BrushEngine warm_engine;
        EraseGridWithBrush(warmup, warm_engine, 4 * Tile::SIZE, 4 * Tile::SIZE);
    }

    const size_t rss_baseline_kb = ReadProcessRssKb();
    Canvas canvas(8000, 8000, 300.0);
    assert(canvas.TotalMemoryBytes() == 0);
    assert(canvas.ActiveLayer() && canvas.ActiveLayer()->Grid().ActiveTileCount() == 0);

    const size_t rss_empty_kb = ReadProcessRssKb();
    const size_t empty_delta_kb = (rss_empty_kb > rss_baseline_kb) ? (rss_empty_kb - rss_baseline_kb) : 0;
    assert(empty_delta_kb <= 1024);

    // Pinta 10x10 tiles (100 tiles = 25.6 MB)
    TouchAndFillTiles(canvas, 10, 10, Color32(230, 40, 40, 255));
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 100);
    assert(canvas.TotalMemoryBytes() == 100ULL * Tile::BYTE_SIZE);

    const size_t rss_painted_kb = ReadProcessRssKb();
    assert(rss_painted_kb >= rss_empty_kb + 15000);

    BrushEngine engine;
    // Passar borracha sobre area vazia nao deve alocar nenhum tile
    BrushParams eraser;
    eraser.mode = BrushPaintMode::Eraser;
    eraser.size = 200.0;
    eraser.hardness = 1.0;
    eraser.density = 1.0;
    engine.SetParams(eraser);
    engine.SetStabilizerLevel(0);
    engine.BeginStroke(canvas, StrokePoint(Vec2(6000.0, 6000.0), 1.0, 0.0, 0.0, 1.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(6400.0, 6400.0), 1.0, 0.0, 0.0, 9.0));
    engine.EndStroke(canvas);
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 100);
    assert(engine.StrokeOldTiles().empty());

    // Apaga toda a regiao 10x10 tiles (2560x2560 px) com borracha
    EraseGridWithBrush(canvas, engine, 10 * Tile::SIZE, 10 * Tile::SIZE);
    engine.ClearStrokeOldTiles();
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 0);
    assert(canvas.TotalMemoryBytes() == 0);

    const size_t rss_after_erase_kb = ReadProcessRssKb();
    std::cout << "  -> RSS baseline=" << rss_baseline_kb
              << " KB, empty=" << rss_empty_kb
              << " KB, painted(100 tiles)=" << rss_painted_kb
              << " KB, after_erase=" << rss_after_erase_kb << " KB" << std::endl;

#if defined(__linux__)
    // Deve devolver ao menos 80% do incremento de RSS ao SO (tiles de 256 KB via mmap/malloc_trim)
    const size_t peak_gain = rss_painted_kb - rss_empty_kb;
    const size_t residual = (rss_after_erase_kb > rss_empty_kb) ? (rss_after_erase_kb - rss_empty_kb) : 0;
    assert(residual * 5 <= peak_gain);
#endif
}

void TestSelectionClearAndCrop() {
    std::cout << "[Teste 2] Poda em SelectionTool::ClearSelectedPixels e Canvas::Crop..." << std::endl;
    Canvas canvas(2048, 2048, 300.0);
    TouchAndFillTiles(canvas, 2, 2, Color32(0, 180, 90, 255));
    assert(canvas.TotalMemoryBytes() == 4ULL * Tile::BYTE_SIZE);

    canvas.GetSelection().SelectRect(RectI(0, 0, 512, 512));
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    RectI cleared = SelectionTool::ClearSelectedPixels(canvas, &old_tiles);
    assert(!cleared.IsEmpty());
    assert(old_tiles.size() == 4);
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 0);
    assert(canvas.TotalMemoryBytes() == 0);

    // Pinta fora e dentro, depois recorta para regiao vazia -> deve zerar memoria
    canvas.ActiveLayer()->Grid().SetPixel(50, 50, Color32(255, 255, 0, 255));
    assert(canvas.TotalMemoryBytes() == Tile::BYTE_SIZE);
    assert(IsOk(canvas.Crop(RectI(1000, 1000, 1500, 1500))));
    assert(canvas.TotalMemoryBytes() == 0);
}

void TestUndoRedoAndRollbackPruning() {
    std::cout << "[Teste 3] Poda em Undo/Redo e DocumentTransaction::Rollback..." << std::endl;
    Canvas canvas(1024, 1024, 300.0);
    HistoryManager history;
    BrushEngine engine;

    // Pinta dentro da transacao
    {
        DocumentTransaction tx(canvas, history, "Pintar");
        tx.TouchTile(canvas.ActiveLayer()->Id(), 0, 0);
        Tile* t = canvas.ActiveLayer()->Grid().GetOrCreateTile(0, 0);
        t->Clear(Color32(100, 150, 250, 255));
        tx.Commit();
    }
    assert(canvas.TotalMemoryBytes() == Tile::BYTE_SIZE);

    // Apaga com borracha dentro da transacao -> EndStroke antes do Commit
    {
        DocumentTransaction tx(canvas, history, "Apagar");
        EraseGridWithBrush(canvas, engine, Tile::SIZE, Tile::SIZE);
        tx.CaptureOldTiles(canvas.ActiveLayer()->Id(), engine.StrokeOldTiles());
        tx.Commit();
    }
    assert(canvas.TotalMemoryBytes() == 0);

    // Undo do apagar restaura o tile pintado
    assert(history.Undo(canvas));
    assert(canvas.TotalMemoryBytes() == Tile::BYTE_SIZE);

    // Redo do apagar poda novamente ate 0
    assert(history.Redo(canvas));
    assert(canvas.TotalMemoryBytes() == 0);

    // Undo do apagar + Undo da pintura restaura 0 bytes
    assert(history.Undo(canvas));
    assert(history.Undo(canvas));
    assert(canvas.TotalMemoryBytes() == 0);

    // Rollback de transacao com tile transparente residual deve podar
    {
        DocumentTransaction tx(canvas, history, "Abortado");
        tx.TouchTile(canvas.ActiveLayer()->Id(), 1, 1);
        Tile* t = canvas.ActiveLayer()->Grid().GetOrCreateTile(1, 1);
        t->SetPixel(0, 0, Color32(12, 34, 56, 255));
        tx.Rollback();
    }
    assert(canvas.TotalMemoryBytes() == 0);
}

void TestAdoptOldTilesSharesStrokeSnapshot() {
    std::cout << "[Teste 3b] AdoptOldTiles compartilha o snapshot do traço sem copiar..." << std::endl;
    Canvas canvas(1024, 1024, 300.0);
    HistoryManager history;
    BrushEngine engine;
    const Color32 kPainted(100, 150, 250, 255);

    {
        DocumentTransaction tx(canvas, history, "Pintar");
        tx.TouchTile(canvas.ActiveLayer()->Id(), 0, 0);
        canvas.ActiveLayer()->Grid().GetOrCreateTile(0, 0)->Clear(kPainted);
        tx.Commit();
    }

    {
        DocumentTransaction tx(canvas, history, "Apagar");
        // Um único traço, como na UI: cada BeginStroke zera os snapshots do engine, então o
        // EraseGridWithBrush (vários traços) não serve aqui.
        BrushParams eraser;
        eraser.mode = BrushPaintMode::Eraser;
        eraser.size = 320.0;
        eraser.hardness = 1.0;
        eraser.density = 1.0;
        engine.SetParams(eraser);
        engine.SetStabilizerLevel(0);
        const double row = Tile::SIZE / 2.0;
        engine.BeginStroke(canvas, StrokePoint(Vec2(0.0, row), 1.0, 0.0, 0.0, 0.0));
        engine.UpdateStroke(canvas, StrokePoint(Vec2(Tile::SIZE, row), 1.0, 0.0, 0.0, 8.0));
        engine.EndStroke(canvas);
        assert(canvas.ActiveLayer()->Grid().GetPixel(0, 0) != kPainted);
        const auto& snapshots = engine.StrokeOldTiles();
        const TilePtr snapshot = snapshots.at(SparseGrid::MakeKey(0, 0));
        const long refs_before = snapshot.use_count();
        tx.AdoptOldTiles(canvas.ActiveLayer()->Id(), snapshots);
        // O histórico passa a dividir o mesmo tile: nenhuma cópia nova de 256 KB.
        assert(snapshot.use_count() == refs_before + 1);
        tx.Commit();
    }
    engine.ClearStrokeOldTiles();
    assert(canvas.TotalMemoryBytes() == 0);

    // O snapshot sobrevive ao Clear do engine e o undo restaura a tinta original.
    assert(history.Undo(canvas));
    const Tile* restored = canvas.ActiveLayer()->Grid().GetTile(0, 0);
    assert(restored != nullptr);
    assert(restored->GetPixel(0, 0) == kPainted);

    assert(history.Redo(canvas));
    assert(canvas.TotalMemoryBytes() == 0);
}

void TestTransparentGhostRgbAndImport() {
    std::cout << "[Teste 4] Ignora pixels com RGB residual e alfa 0 (tile e importacao PNG)..." << std::endl;
    Canvas canvas(256, 256, 300.0);
    Tile* t = canvas.ActiveLayer()->Grid().GetOrCreateTile(0, 0);
    t->Data()[123] = Color32(255, 80, 10, 0);
    assert(t->IsCompletelyTransparent());
    canvas.ActiveLayer()->Grid().PruneEmptyTiles();
    assert(canvas.TotalMemoryBytes() == 0);

    fs::path tmp_png = fs::temp_directory_path() / "draw_f5a_transparent_noise.png";
    QImage img(128, 128, QImage::Format_RGBA8888);
    img.fill(QColor(200, 100, 50, 0));
    assert(img.save(QString::fromStdString(tmp_png.string())));

    Canvas imported(1, 1, 300.0);
    FileManager fm;
    assert(IsOk(fm.OpenDocument(tmp_png.string(), imported)));
    assert(imported.TotalMemoryBytes() == 0);
    fs::remove(tmp_png);
}

// F20: a dica do pixel com alfa guardada no Tile nunca pode deixar resposta velha, mesmo com escrita
// direta por Data() sem MarkDirty (é assim que filtros, histórico e coop escrevem).
void TestTransparencyHintNeverGoesStale() {
    std::cout << "[Teste 5] Transparencia do tile acompanha escrita direta por Data()..." << std::endl;
    const Color32 faint_ink(10, 20, 30, 1);
    const Color32 ghost_rgb(9, 9, 9, 0);
    const size_t positions[] = {0, 1, 2, 255, 256, Tile::PIXEL_COUNT / 2,
                                Tile::PIXEL_COUNT - 2, Tile::PIXEL_COUNT - 1};

    Tile tile;
    assert(tile.IsCompletelyTransparent());
    for (size_t first : positions) {
        for (size_t second : positions) {
            if (first == second) {
                continue;
            }
            tile.Data()[first] = faint_ink;
            assert(!tile.IsCompletelyTransparent());
            tile.Data()[second] = faint_ink;
            assert(!tile.IsCompletelyTransparent());
            tile.Data()[first] = ghost_rgb;   // apaga o pixel que a varredura achou; resta `second`
            assert(!tile.IsCompletelyTransparent());
            tile.Data()[second] = Color32::Transparent();
            assert(tile.IsCompletelyTransparent());
        }
    }

    // Sequência pseudoaleatória fixa contra a resposta de referência (algum dos pixels tem alfa?).
    constexpr int kRandomSteps = 4000;
    uint32_t seed = 20261209u;
    bool has_alpha[std::size(positions)] = {};
    for (int step = 0; step < kRandomSteps; ++step) {
        seed = seed * 1664525u + 1013904223u;
        const size_t slot = (seed >> 24) % std::size(positions);
        const bool paint = ((seed >> 16) & 1u) != 0;
        tile.Data()[positions[slot]] = paint ? faint_ink : ghost_rgb;
        has_alpha[slot] = paint;
        bool any_alpha = false;
        for (bool slot_has_alpha : has_alpha) {
            any_alpha = any_alpha || slot_has_alpha;
        }
        assert(tile.IsCompletelyTransparent() == !any_alpha);
    }

    // Cópia e movimento levam os pixels; a dica herdada continua sendo só uma dica.
    tile.Clear();
    tile.Data()[Tile::PIXEL_COUNT - 1] = faint_ink;
    assert(!tile.IsCompletelyTransparent());
    Tile copy(tile);
    assert(!copy.IsCompletelyTransparent());
    copy.Clear();
    assert(copy.IsCompletelyTransparent());
    assert(!tile.IsCompletelyTransparent());

    Tile moved(std::move(tile));
    assert(!moved.IsCompletelyTransparent());
    Tile assigned;
    assigned = moved;
    assert(!assigned.IsCompletelyTransparent());
    assigned = Tile();
    assert(assigned.IsCompletelyTransparent());
}

} // namespace

// F20: a varredura do ladrilho vazio anda em blocos de 16 pixels. Um único pixel com alfa mínimo,
// em qualquer posição do bloco e em qualquer bloco, tem de ser visto; cor sem alfa não conta.
void TestTransparencyScanSeesEveryPixel() {
    std::cout << "[Teste 6] Varredura de transparencia enxerga um pixel em qualquer posicao..." << std::endl;
    constexpr size_t kEdgeSpan = 96;      // cobre mais de um bloco de 16 em cada ponta do ladrilho
    constexpr size_t kMiddleStride = 61;  // primo: passa por todas as posições dentro do bloco
    const Color32 faint_ink(0, 0, 0, 1);
    const Color32 ghost_rgb(255, 255, 255, 0);

    std::vector<size_t> positions;
    for (size_t i = 0; i < kEdgeSpan; ++i) {
        positions.push_back(i);
        positions.push_back(Tile::PIXEL_COUNT - 1 - i);
    }
    for (size_t i = kEdgeSpan; i < Tile::PIXEL_COUNT - kEdgeSpan; i += kMiddleStride) {
        positions.push_back(i);
    }

    Tile tile;
    for (size_t position : positions) {
        // A dica aponta para o pixel da rodada anterior, já apagado: cada consulta varre de novo.
        tile.Data()[position] = faint_ink;
        assert(!tile.IsCompletelyTransparent());
        tile.Data()[position] = Color32::Transparent();
        assert(tile.IsCompletelyTransparent());
    }

    // Cor em todos os pixels, alfa em nenhum: continua transparente. Com um alfa só, deixa de ser.
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        tile.Data()[i] = ghost_rgb;
    }
    assert(tile.IsCompletelyTransparent());
    for (size_t position : {size_t{0}, Tile::PIXEL_COUNT / 2 + 7, Tile::PIXEL_COUNT - 1}) {
        tile.Data()[position] = Color32(255, 255, 255, 1);
        assert(!tile.IsCompletelyTransparent());
        tile.Data()[position] = ghost_rgb;
        assert(tile.IsCompletelyTransparent());
    }
}

// A borracha trata o ladrilho alocado e todo transparente como área vazia: não guarda a cópia de
// antes (256 KB por ladrilho) nem marca nada para repintar. No fim do traço o ladrilho é podado.
void TestEraserSkipsAllocatedEmptyTile() {
    std::cout << "[Teste 7] Borracha pula o ladrilho alocado e vazio..." << std::endl;
    Canvas canvas(1024, 1024);
    (void)canvas.ActiveLayer()->Grid().GetOrCreateTile(1, 1);
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 1);

    BrushEngine engine;
    BrushParams eraser;
    eraser.mode = BrushPaintMode::Eraser;
    eraser.size = 40.0;
    eraser.hardness = 1.0;
    eraser.density = 1.0;
    engine.SetParams(eraser);
    engine.SetStabilizerLevel(0);
    // O traço inteiro cabe no ladrilho (1, 1), que cobre 256..511 nos dois eixos.
    engine.BeginStroke(canvas, StrokePoint(Vec2(320.0, 320.0), 1.0, 0.0, 0.0, 1.0));
    engine.UpdateStroke(canvas, StrokePoint(Vec2(440.0, 440.0), 1.0, 0.0, 0.0, 9.0));
    assert(engine.StrokeDabCount() > 0);
    assert(engine.LastDirtyTiles().empty());
    assert(engine.StrokeOldTiles().empty());
    engine.EndStroke(canvas);
    assert(engine.StrokeOldTiles().empty());
    assert(canvas.ActiveLayer()->Grid().ActiveTileCount() == 0);
}

int main() {
    std::cout << "=== DRAW Studio: Suite de Testes F5a (Poda de Tiles e RSS) ===" << std::endl;
    RegisterQtRasterCodec();
    TestEmpty8000CanvasAndRssAfterErase();
    TestSelectionClearAndCrop();
    TestUndoRedoAndRollbackPruning();
    TestAdoptOldTilesSharesStrokeSnapshot();
    TestTransparentGhostRgbAndImport();
    TestTransparencyHintNeverGoesStale();
    TestTransparencyScanSeesEveryPixel();
    TestEraserSkipsAllocatedEmptyTile();
    std::cout << "\nTODOS OS TESTES DE F5a PASSARAM COM SUCESSO!" << std::endl;
    return 0;
}
