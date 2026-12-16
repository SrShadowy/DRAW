// F51 — girar e espelhar o documento inteiro (não a vista).
//
// Cobre o motor puro (core/): para onde vai cada pixel, largura e altura no giro de 90°, idas e voltas
// bit a bit (quatro giros, dois espelhos), máscara, umidade, Linework, seleção e o item de desfazer.
// O menu Imagem → Girar/Espelhar é verificado em CanvasReorientUi.

#include "../src/core/canvas/canvas.hpp"
#include "../src/core/canvas/canvas_grid_ops.hpp"
#include "../src/core/history/history_manager.hpp"
#include "../src/core/history/history_operations.hpp"
#include "../src/core/linework/linework_model.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/core/selection/selection.hpp"
#include "canvas_pixel_hash.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

// Folha retangular que atravessa emendas de ladrilho nas duas direções (256 px).
constexpr int32_t kWidth = 300;
constexpr int32_t kHeight = 520;
constexpr Color32 kRed(255, 0, 0, 255);
constexpr Color32 kMaskOn(0, 0, 0, 255);
constexpr Color32 kWetOn(0, 0, 0, 128);

constexpr CanvasOrientation kAll[] = {CanvasOrientation::RotateCw, CanvasOrientation::RotateCcw,
                                      CanvasOrientation::Rotate180, CanvasOrientation::FlipHorizontal,
                                      CanvasOrientation::FlipVertical};

ControlNode Node(double x, double y) {
    ControlNode n;
    n.position = Vec2(x, y);
    n.weight = 6;
    return n;
}

// Documento com degradê numa camada, máscara, umidade e uma camada de Linework.
Canvas MakeDocument() {
    Canvas canvas(kWidth, kHeight, 72.0);
    Layer* paint = canvas.GetLayer(0);
    for (int32_t y = 0; y < kHeight; y += 3) {
        for (int32_t x = 0; x < kWidth; x += 2) {
            paint->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(x), static_cast<uint8_t>(y),
                                                 static_cast<uint8_t>(x ^ y), 255));
        }
    }
    paint->EnableMask();
    paint->MaskGrid().SetPixel(5, 270, kMaskOn);
    paint->WetGrid().SetPixel(290, 10, kWetOn);
    LayerPtr lines = canvas.AddLayer("Linhas", LayerType::VectorLinework);
    LineworkStroke stroke;
    stroke.nodes = {Node(20.5, 30.25), Node(150, 400), Node(280, 260.75)};
    assert(lines->Linework()->AddStroke(stroke) != kInvalidStrokeId);
    RasterizeLineworkInCanvas(*lines->Linework(), lines->Grid(), canvas.Width(), canvas.Height());
    return canvas;
}

void TestPixelDestinations() {
    std::cout << "[1] Cada pixel vai para o lugar exato; o giro de 90° troca largura e altura" << std::endl;
    constexpr int32_t kX = 7;
    constexpr int32_t kY = 300;
    struct Expect {
        CanvasOrientation op;
        int32_t w;
        int32_t h;
        int32_t x;
        int32_t y;
    };
    const Expect expects[] = {
        {CanvasOrientation::RotateCw, kHeight, kWidth, kHeight - 1 - kY, kX},
        {CanvasOrientation::RotateCcw, kHeight, kWidth, kY, kWidth - 1 - kX},
        {CanvasOrientation::Rotate180, kWidth, kHeight, kWidth - 1 - kX, kHeight - 1 - kY},
        {CanvasOrientation::FlipHorizontal, kWidth, kHeight, kWidth - 1 - kX, kY},
        {CanvasOrientation::FlipVertical, kWidth, kHeight, kX, kHeight - 1 - kY},
    };
    for (const Expect& e : expects) {
        Canvas canvas(kWidth, kHeight);
        Layer* layer = canvas.GetLayer(0);
        layer->Grid().SetPixel(kX, kY, kRed);
        layer->EnableMask();
        layer->MaskGrid().SetPixel(kX, kY, kMaskOn);
        layer->WetGrid().SetPixel(kX, kY, kWetOn);
        assert(canvas.Reorient(e.op) == Status::Success);
        assert(canvas.Width() == e.w && canvas.Height() == e.h);
        assert(layer->Grid().GetPixel(e.x, e.y) == kRed);
        assert(layer->Grid().GetPixel(kX, kY).a == 0 || (e.x == kX && e.y == kY));
        assert(layer->MaskGrid().GetPixel(e.x, e.y).a == 255);
        assert(layer->WetGrid().GetPixel(e.x, e.y).a == 128);
    }
}

void TestRoundTripsAreBitExact() {
    std::cout << "[2] Quatro giros, ida e volta e dois espelhos devolvem o mesmo documento" << std::endl;
    const Canvas original = MakeDocument();
    const uint64_t hash = TestHash::HashCanvasPixels(original);
    const std::vector<std::vector<CanvasOrientation>> trips = {
        {CanvasOrientation::RotateCw, CanvasOrientation::RotateCw, CanvasOrientation::RotateCw,
         CanvasOrientation::RotateCw},
        {CanvasOrientation::RotateCcw, CanvasOrientation::RotateCcw, CanvasOrientation::RotateCcw,
         CanvasOrientation::RotateCcw},
        {CanvasOrientation::RotateCw, CanvasOrientation::RotateCcw},
        {CanvasOrientation::Rotate180, CanvasOrientation::Rotate180},
        {CanvasOrientation::FlipHorizontal, CanvasOrientation::FlipHorizontal},
        {CanvasOrientation::FlipVertical, CanvasOrientation::FlipVertical},
        {CanvasOrientation::FlipHorizontal, CanvasOrientation::FlipVertical, CanvasOrientation::Rotate180},
    };
    for (const auto& trip : trips) {
        Canvas canvas = MakeDocument();
        for (CanvasOrientation op : trip) {
            assert(canvas.Reorient(op) == Status::Success);
        }
        assert(canvas.Width() == kWidth && canvas.Height() == kHeight);
        assert(TestHash::HashCanvasPixels(canvas) == hash);
        const Layer* lines = canvas.GetLayer(1);
        const Layer* lines_before = original.GetLayer(1);
        const auto& nodes = lines->Linework()->Strokes().front().nodes;
        const auto& nodes_before = lines_before->Linework()->Strokes().front().nodes;
        for (size_t i = 0; i < nodes.size(); ++i) {
            assert(nodes[i].position.x == nodes_before[i].position.x);
            assert(nodes[i].position.y == nodes_before[i].position.y);
        }
    }
}

void TestEveryOperationChangesTheDocument() {
    std::cout << "[3] Cada operação sozinha muda os pixels e a inversa desfaz" << std::endl;
    const uint64_t hash = TestHash::HashCanvasPixels(MakeDocument());
    for (CanvasOrientation op : kAll) {
        Canvas canvas = MakeDocument();
        assert(canvas.Reorient(op) == Status::Success);
        assert(TestHash::HashCanvasPixels(canvas) != hash);
        assert(canvas.Reorient(InverseOrientation(op)) == Status::Success);
        assert(TestHash::HashCanvasPixels(canvas) == hash);
    }
}

void TestLineworkFollows() {
    std::cout << "[4] Linework: os nós giram com a folha e o desenho é rasterizado de novo" << std::endl;
    Canvas canvas = MakeDocument();
    assert(canvas.Reorient(CanvasOrientation::RotateCw) == Status::Success);
    const Layer* lines = canvas.GetLayer(1);
    const ControlNode& first = lines->Linework()->Strokes().front().nodes.front();
    assert(first.position.x == kHeight - 30.25 && first.position.y == 20.5);
    assert(lines->Grid().ActiveTileCount() > 0);
    const RectI bounds = lines->Grid().ContentBounds();
    assert(bounds.x1 <= canvas.Width() && bounds.y1 <= canvas.Height());
}

void TestSelectionFollows() {
    std::cout << "[5] Seleção retangular e por máscara acompanham o giro" << std::endl;
    Canvas rect_doc(kWidth, kHeight);
    rect_doc.GetSelection().SelectRect(RectI(10, 20, 50, 100));
    assert(rect_doc.Reorient(CanvasOrientation::RotateCw) == Status::Success);
    const RectI moved = rect_doc.GetSelection().Bounds();
    assert(moved.x0 == kHeight - 100 && moved.y0 == 10 && moved.x1 == kHeight - 20 && moved.y1 == 50);

    Canvas mask_doc(kWidth, kHeight);
    SparseGrid mask;
    mask.SetPixel(12, 34, kMaskOn);
    mask_doc.GetSelection().SelectMask(std::move(mask), RectI(12, 34, 13, 35));
    assert(mask_doc.Reorient(CanvasOrientation::FlipHorizontal) == Status::Success);
    assert(mask_doc.GetSelection().MaskGrid().GetPixel(kWidth - 1 - 12, 34).a == 255);
    assert(mask_doc.GetSelection().Bounds().x0 == kWidth - 13);
}

void TestUndoIsOneStep() {
    std::cout << "[6] Um giro = um item de desfazer; desfazer e refazer voltam bit a bit" << std::endl;
    Canvas canvas = MakeDocument();
    const uint64_t before = TestHash::HashCanvasPixels(canvas);
    auto data = std::make_shared<CropCanvasData>();
    CaptureCanvasSizeSnapshot(canvas, *data, /*previous=*/true);
    assert(canvas.Reorient(CanvasOrientation::RotateCcw) == Status::Success);
    CaptureCanvasSizeSnapshot(canvas, *data, /*previous=*/false);
    const uint64_t after = TestHash::HashCanvasPixels(canvas);
    assert(data->Bytes() > 0);

    HistoryManager history;
    history.RecordCanvasResize(data, "Girar Canvas 90° Anti-horário");
    assert(history.Undo(canvas));
    assert(!history.CanUndo());
    assert(canvas.Width() == kWidth && canvas.Height() == kHeight);
    assert(TestHash::HashCanvasPixels(canvas) == before);
    assert(history.Redo(canvas));
    assert(canvas.Width() == kHeight && canvas.Height() == kWidth);
    assert(TestHash::HashCanvasPixels(canvas) == after);
}

void TestPixelsOutsideTheSheetAreDropped() {
    std::cout << "[7] Pixel fora da folha não vai parar dentro dela" << std::endl;
    SparseGrid grid;
    grid.SetPixel(kWidth + 3, 10, kRed);   // além da borda direita
    grid.SetPixel(-2, 10, kRed);
    const SparseGrid flipped = ReorientGrid(grid, CanvasOrientation::FlipHorizontal, kWidth, kHeight);
    assert(flipped.ActiveTileCount() == 0);
}

} // namespace

int main(int, char**) {
    TestPixelDestinations();
    TestRoundTripsAreBitExact();
    TestEveryOperationChangesTheDocument();
    TestLineworkFollows();
    TestSelectionFollows();
    TestUndoIsOneStep();
    TestPixelsOutsideTheSheetAreDropped();
    std::cout << "CanvasReorient: todos os testes passaram." << std::endl;
    return 0;
}
