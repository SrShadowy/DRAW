// F44 — Redimensionar o canvas atual (tamanho do canvas, sem reamostrar o desenho).
//
// Cobre o motor puro (core/): crescer/diminuir com as duas âncoras, DPI, máscara, umidade,
// seleção, Linework e o snapshot de desfazer/refazer (CaptureCanvasSizeSnapshot +
// RecordCanvasResize). A UI (diálogo/menu) é verificada em UiInteractions.

#include "../src/core/canvas/canvas.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/history/history_operations.hpp"
#include "../src/core/linework/linework_model.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/core/selection/selection.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

constexpr Color32 kRed(255, 0, 0, 255);
constexpr Color32 kBlue(0, 0, 255, 255);
constexpr Color32 kMaskOn(0, 0, 0, 255);
constexpr Color32 kWetOn(0, 0, 0, 128);

ControlNode Node(double x, double y, float weight = 8) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.weight = weight;
    return n;
}

LineworkStroke Stroke(std::vector<ControlNode> nodes) {
    LineworkStroke s;
    s.nodes = std::move(nodes);
    return s;
}

int32_t OpaquePixelCount(const SparseGrid& grid) {
    int32_t count = 0;
    for (const auto& [key, tile] : grid.Tiles()) {
        const Color32* data = tile->Data();
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            if (data[i].a != 0) {
                ++count;
            }
        }
    }
    return count;
}

bool HasTileOutsideCanvas(const SparseGrid& grid, int32_t width, int32_t height) {
    const int32_t tiles_x = (width + Tile::SIZE - 1) / Tile::SIZE;
    const int32_t tiles_y = (height + Tile::SIZE - 1) / Tile::SIZE;
    for (const auto& [key, tile] : grid.Tiles()) {
        const int32_t tx = SparseGrid::KeyToTileX(key);
        const int32_t ty = SparseGrid::KeyToTileY(key);
        if (tx < 0 || ty < 0 || tx >= tiles_x || ty >= tiles_y) {
            return true;
        }
    }
    return false;
}

void TestGrowTopLeft() {
    std::cout << "[1] Crescer pela âncora superior esquerda mantém as coordenadas..." << std::endl;
    Canvas canvas(100, 100);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(10, 10, kRed);

    assert(canvas.ResizeCanvas(200, 150, CanvasAnchor::TopLeft) == Status::Success);

    assert(canvas.Width() == 200);
    assert(canvas.Height() == 150);
    assert(layer->Grid().GetPixel(10, 10) == kRed);
    assert(layer->Grid().GetPixel(150, 120).a == 0);
    assert(OpaquePixelCount(layer->Grid()) == 1);
}

void TestGrowCenter() {
    std::cout << "[2] Crescer pela âncora central desloca o desenho pela metade..." << std::endl;
    Canvas canvas(100, 100);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(10, 10, kRed);

    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);

    // (200-100)/2 = 50 e (160-100)/2 = 30.
    assert(layer->Grid().GetPixel(60, 40) == kRed);
    assert(layer->Grid().GetPixel(10, 10).a == 0);
    assert(OpaquePixelCount(layer->Grid()) == 1);
}

void TestShrinkTopLeftDiscardsContent() {
    std::cout << "[3] Diminuir descarta o conteúdo fora e não o ressuscita ao crescer..." << std::endl;
    Canvas canvas(200, 160);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(10, 10, kRed);
    layer->Grid().SetPixel(150, 150, kBlue);

    assert(canvas.ResizeCanvas(100, 100, CanvasAnchor::TopLeft) == Status::Success);
    assert(canvas.Width() == 100);
    assert(canvas.Height() == 100);
    assert(layer->Grid().GetPixel(10, 10) == kRed);
    assert(OpaquePixelCount(layer->Grid()) == 1);

    // Crescer de volta NÃO pode revelar o pixel que ficou fora no encolhimento.
    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::TopLeft) == Status::Success);
    assert(layer->Grid().GetPixel(150, 150).a == 0);
    assert(OpaquePixelCount(layer->Grid()) == 1);
}

void TestShrinkCenterKeepsCenter() {
    std::cout << "[4] Encolher pela âncora central mantém o centro e descarta a borda..." << std::endl;
    Canvas canvas(100, 100);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(50, 50, kRed);   // centro
    layer->Grid().SetPixel(10, 10, kBlue);  // borda que fica fora

    assert(canvas.ResizeCanvas(60, 60, CanvasAnchor::Center) == Status::Success);

    // (60-100)/2 = -20: (50,50) -> (30,30); (10,10) -> (-10,-10), descartado.
    assert(layer->Grid().GetPixel(30, 30) == kRed);
    assert(OpaquePixelCount(layer->Grid()) == 1);

    assert(canvas.ResizeCanvas(100, 100, CanvasAnchor::Center) == Status::Success);
    assert(layer->Grid().GetPixel(50, 50) == kRed);
    assert(layer->Grid().GetPixel(10, 10).a == 0);
}

void TestGrowShrinkRoundTripIsBitExact() {
    std::cout << "[5] Crescer e voltar ao tamanho original devolve o mesmo hash de pixels..." << std::endl;
    Canvas canvas(120, 90);
    Layer* layer = canvas.GetLayer(0);
    for (int32_t y = 0; y < 80; y += 7) {
        for (int32_t x = 0; x < 110; x += 5) {
            layer->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y),
                                                 static_cast<uint8_t>(x + y), 200));
        }
    }
    const uint64_t before = TestHash::HashCanvasPixels(canvas);

    assert(canvas.ResizeCanvas(300, 240, CanvasAnchor::Center) == Status::Success);
    assert(canvas.ResizeCanvas(120, 90, CanvasAnchor::Center) == Status::Success);

    assert(TestHash::HashCanvasPixels(canvas) == before);
}

void TestDpi() {
    std::cout << "[6] DPI muda sem tocar nos pixels e valores inválidos são ignorados..." << std::endl;
    Canvas canvas(100, 100, 300.0);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(10, 10, kRed);

    canvas.SetDPI(150.0);
    assert(canvas.DPI() == 150.0);
    assert(layer->Grid().GetPixel(10, 10) == kRed);

    canvas.SetDPI(0.0);
    assert(canvas.DPI() == 150.0);
    canvas.SetDPI(-5.0);
    assert(canvas.DPI() == 150.0);
    canvas.SetDPI(std::nan(""));
    assert(canvas.DPI() == 150.0);
    canvas.SetDPI(kMaxCanvasDpi + 1);
    assert(canvas.DPI() == 150.0);
}

void TestInvalidDimensions() {
    std::cout << "[7] Dimensões fora do contrato devolvem InvalidParam sem mudar o canvas..." << std::endl;
    Canvas canvas(100, 100);
    assert(canvas.ResizeCanvas(0, 100, CanvasAnchor::TopLeft) == Status::InvalidParam);
    assert(canvas.ResizeCanvas(100, 0, CanvasAnchor::TopLeft) == Status::InvalidParam);
    assert(canvas.ResizeCanvas(kMaxCanvasDimensionPx + 1, 100, CanvasAnchor::TopLeft) ==
           Status::InvalidParam);
    assert(canvas.Width() == 100);
    assert(canvas.Height() == 100);
}

void TestSelectionFollowsContent() {
    std::cout << "[8] A seleção retangular acompanha o deslocamento e é recortada..." << std::endl;
    Canvas canvas(100, 100);
    canvas.GetSelection().SelectRect(RectI(10, 10, 40, 40));

    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);
    const Selection& sel = canvas.GetSelection();
    assert(sel.HasSelection());
    assert(sel.Kind() == SelectionKind::Rect);
    assert(sel.Bounds().x0 == 60 && sel.Bounds().x1 == 90);
    assert(sel.Bounds().y0 == 40 && sel.Bounds().y1 == 70);

    // Encolher até a seleção ficar fora dos limites limpa a seleção.
    Canvas small(100, 100);
    small.GetSelection().SelectRect(RectI(10, 10, 20, 20));
    assert(small.ResizeCanvas(5, 5, CanvasAnchor::TopLeft) == Status::Success);
    assert(!small.GetSelection().HasSelection());
}

void TestMaskSelectionFollowsAndClips() {
    std::cout << "[9] Seleção por máscara segue o deslocamento e perde o que fica fora..." << std::endl;
    Canvas canvas(100, 100);
    SparseGrid mask;
    mask.SetPixel(10, 10, kMaskOn);
    mask.SetPixel(20, 20, kMaskOn);
    canvas.GetSelection().SelectMask(std::move(mask), RectI(10, 10, 21, 21));

    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);
    Selection& sel = canvas.GetSelection();
    assert(sel.Kind() == SelectionKind::Mask);
    assert(sel.IsSelected(60, 40));
    assert(sel.IsSelected(70, 50));
    assert(sel.Bounds().x0 == 60 && sel.Bounds().y0 == 40);

    // Encolher para 65x60: (60,40) fica, (70,50) cai (x >= 65).
    assert(canvas.ResizeCanvas(65, 60, CanvasAnchor::TopLeft) == Status::Success);
    assert(sel.IsSelected(60, 40));
    assert(!sel.IsSelected(70, 50));
    assert(sel.Bounds().x1 == 65);
    assert(sel.Bounds().y1 == 51);
}

void TestMaskGridRemap() {
    std::cout << "[10] A máscara da camada acompanha o conteúdo..." << std::endl;
    Canvas canvas(100, 100);
    Layer* layer = canvas.GetLayer(0);
    layer->EnableMask();
    layer->MaskGrid().SetPixel(10, 10, kMaskOn);

    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);
    assert(layer->MaskGrid().GetPixel(60, 40).a == 255);
    assert(layer->MaskGrid().GetPixel(10, 10).a == 0);

    // Encolher pela âncora superior esquerda descarta a máscara fora dos limites.
    assert(canvas.ResizeCanvas(50, 40, CanvasAnchor::TopLeft) == Status::Success);
    assert(layer->MaskGrid().GetPixel(60, 40).a == 0);
    assert(layer->MaskGrid().ActiveTileCount() == 0);
}

void TestWetPlanRemap() {
    std::cout << "[11] O plano de umidade acompanha o conteúdo..." << std::endl;
    Canvas canvas(100, 100);
    Layer* layer = canvas.GetLayer(0);
    layer->WetGrid().SetPixel(20, 20, kWetOn);

    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);
    assert(layer->WetGrid().GetPixel(70, 50).a == 128);
    assert(layer->WetGrid().GetPixel(20, 20).a == 0);

    assert(canvas.ResizeCanvas(60, 60, CanvasAnchor::TopLeft) == Status::Success);
    assert(layer->WetGrid().GetPixel(70, 50).a == 0);
    assert(layer->WetGrid().ActiveTileCount() == 0);
}

void TestLineworkResize() {
    std::cout << "[12] Linework é re-rasterizado e o modelo vetorial é preservado..." << std::endl;
    Canvas canvas(400, 400);
    LayerPtr linework = canvas.AddLayer("Linhas", LayerType::VectorLinework);
    Layer* layer = linework.get();
    assert(layer->Linework() != nullptr);
    assert(layer->Linework()->AddStroke(Stroke({Node(30, 30), Node(80, 80)})) != kInvalidStrokeId);
    assert(layer->Linework()->AddStroke(Stroke({Node(300, 300), Node(350, 350)})) !=
           kInvalidStrokeId);
    RasterizeLineworkInCanvas(*layer->Linework(), layer->Grid(), canvas.Width(), canvas.Height());
    assert(layer->Grid().GetPixel(30, 30).a != 0);
    assert(layer->Grid().GetPixel(300, 300).a != 0);

    // Diminuir para 60x60: só o primeiro traço cabe; o segundo não é rasterizado em ladrilho
    // nenhum. O modelo vetorial continua com os dois traços (limite declarado: nós fora do
    // canvas são preservados e voltam a aparecer se o canvas crescer de novo).
    assert(canvas.ResizeCanvas(60, 60, CanvasAnchor::TopLeft) == Status::Success);
    assert(layer->Linework()->Strokes().size() == 2);
    assert(!HasTileOutsideCanvas(layer->Grid(), 60, 60));
    assert(layer->Grid().GetPixel(30, 30).a != 0);

    // Crescer de novo re-rasteriza o modelo inteiro (comportamento declarado da Linework).
    assert(canvas.ResizeCanvas(400, 400, CanvasAnchor::TopLeft) == Status::Success);
    assert(layer->Grid().GetPixel(300, 300).a != 0);
}

void TestUndoRedoOneStep() {
    std::cout << "[13] Um redimensionamento = um item de desfazer (dimensões, DPI, pixels, máscara,"
                 " umidade)..." << std::endl;
    Canvas canvas(100, 80, 72.0);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(10, 10, kRed);
    layer->EnableMask();
    layer->MaskGrid().SetPixel(10, 10, kMaskOn);
    layer->WetGrid().SetPixel(20, 20, kWetOn);

    auto data = std::make_shared<CropCanvasData>();
    CaptureCanvasSizeSnapshot(canvas, *data, /*previous=*/true);
    assert(data->old_width == 100 && data->old_height == 80);
    assert(data->old_dpi == 72.0);
    assert(data->old_mask_grids.size() == 1);
    assert(data->old_wet_grids.size() == 1);

    assert(canvas.ResizeCanvas(200, 160, CanvasAnchor::Center) == Status::Success);
    canvas.SetDPI(150.0);
    CaptureCanvasSizeSnapshot(canvas, *data, /*previous=*/false);

    HistoryManager history;
    history.RecordCanvasResize(data);
    assert(history.CanUndo());
    assert(history.Undo(canvas));

    assert(canvas.Width() == 100 && canvas.Height() == 80);
    assert(canvas.DPI() == 72.0);
    assert(layer->Grid().GetPixel(10, 10) == kRed);
    assert(layer->MaskGrid().GetPixel(10, 10).a == 255);
    assert(layer->WetGrid().GetPixel(20, 20).a == 128);

    assert(history.Redo(canvas));

    // Deslocamento central: (200-100)/2 = 50 e (160-80)/2 = 40.
    assert(canvas.Width() == 200 && canvas.Height() == 160);
    assert(canvas.DPI() == 150.0);
    assert(layer->Grid().GetPixel(60, 50) == kRed);
    assert(layer->MaskGrid().GetPixel(60, 50).a == 255);
    assert(layer->WetGrid().GetPixel(70, 60).a == 128);
}

void TestSnapshotBytesCountsMasks() {
    std::cout << "[14] Bytes() do snapshot conta os ladrilhos da máscara..." << std::endl;
    Canvas with_mask(100, 100);
    with_mask.GetLayer(0)->EnableMask();
    with_mask.GetLayer(0)->MaskGrid().SetPixel(10, 10, kMaskOn);

    Canvas without_mask(100, 100);

    CropCanvasData masked;
    CropCanvasData plain;
    CaptureCanvasSizeSnapshot(with_mask, masked, true);
    CaptureCanvasSizeSnapshot(without_mask, plain, true);

    assert(masked.Bytes() > plain.Bytes());
    assert(masked.Bytes() > sizeof(CropCanvasData));
}

void TestSnapshotBytesCountsSharedTilesOnce() {
    std::cout << "[15] Crescer sem deslocar: os lados antes/depois dividem os ladrilhos e contam"
                 " uma vez..." << std::endl;
    Canvas canvas(600, 600);
    Layer* layer = canvas.GetLayer(0);
    layer->Grid().SetPixel(10, 10, kRed);
    layer->Grid().SetPixel(300, 300, kBlue);
    const size_t tiles = layer->Grid().ActiveTileCount();
    assert(tiles == 2);

    CropCanvasData grow;
    CaptureCanvasSizeSnapshot(canvas, grow, true);
    assert(canvas.ResizeCanvas(900, 900, CanvasAnchor::TopLeft) == Status::Success);
    CaptureCanvasSizeSnapshot(canvas, grow, false);
    const size_t grow_tile_bytes = grow.Bytes() - sizeof(CropCanvasData);
    assert(grow_tile_bytes == tiles * Tile::BYTE_SIZE);

    // Deslocar reamostra em ladrilhos novos: os dois lados contam.
    CropCanvasData shift;
    CaptureCanvasSizeSnapshot(canvas, shift, true);
    assert(canvas.ResizeCanvas(1000, 1000, CanvasAnchor::Center) == Status::Success);
    CaptureCanvasSizeSnapshot(canvas, shift, false);
    const size_t shift_tile_bytes = shift.Bytes() - sizeof(CropCanvasData);
    assert(shift_tile_bytes == (tiles + layer->Grid().ActiveTileCount()) * Tile::BYTE_SIZE);
}

} // namespace

int main(int, char**) {
    std::cout << "=== F44: Redimensionar o canvas atual ===" << std::endl;

    TestGrowTopLeft();
    TestGrowCenter();
    TestShrinkTopLeftDiscardsContent();
    TestShrinkCenterKeepsCenter();
    TestGrowShrinkRoundTripIsBitExact();
    TestDpi();
    TestInvalidDimensions();
    TestSelectionFollowsContent();
    TestMaskSelectionFollowsAndClips();
    TestMaskGridRemap();
    TestWetPlanRemap();
    TestLineworkResize();
    TestUndoRedoOneStep();
    TestSnapshotBytesCountsMasks();
    TestSnapshotBytesCountsSharedTilesOnce();

    std::cout << "=== Todos os testes de redimensionamento passaram ===" << std::endl;
    return 0;
}
