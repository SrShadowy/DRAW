#include "../src/core/canvas.hpp"
#include "../src/tools/bucket_tool.hpp"
#include "../src/tools/gradient_tool.hpp"
#include "../src/tools/selection_tool.hpp"
#include "../src/tools/transform_tool.hpp"

#include <QApplication>
#include <cassert>
#include <iostream>

using namespace Draw;

namespace {

void TestBucketTool() {
    std::cout << "[Teste 1] Testando BucketTool com borda e selecao..." << std::endl;
    Canvas canvas(128, 128, 300.0);
    Layer* layer = canvas.ActiveLayer();
    assert(layer);

    for (int x = 10; x <= 50; ++x) {
        layer->Grid().SetPixel(x, 10, Color32(0, 0, 0, 255));
        layer->Grid().SetPixel(x, 50, Color32(0, 0, 0, 255));
    }
    for (int y = 10; y <= 50; ++y) {
        layer->Grid().SetPixel(10, y, Color32(0, 0, 0, 255));
        layer->Grid().SetPixel(50, y, Color32(0, 0, 0, 255));
    }

    std::unordered_map<uint64_t, TilePtr> old_tiles;
    const RectI dirty = BucketTool::Fill(canvas, 30, 30, Color32(255, 60, 40, 255), 10, &old_tiles);
    assert(!dirty.IsEmpty());
    assert(!old_tiles.empty());
    assert(layer->Grid().GetPixel(30, 30) == Color32(255, 60, 40, 255));
    assert(layer->Grid().GetPixel(5, 5) == Color32::Transparent());
}

void TestGradientTool() {
    std::cout << "[Teste 2] Testando GradientTool Linear e Radial..." << std::endl;
    Canvas canvas(100, 100, 300.0);
    Layer* layer = canvas.ActiveLayer();
    assert(layer);

    canvas.GetSelection().SelectRect(RectI(10, 10, 60, 60));
    std::unordered_map<uint64_t, TilePtr> old_tiles;
    GradientTool::Apply(
        canvas,
        Vec2(10.0, 10.0),
        Vec2(60.0, 10.0),
        Color32(255, 0, 0, 255),
        Color32(0, 0, 255, 255),
        GradientType::Linear,
        &old_tiles);

    assert(layer->Grid().GetPixel(10, 20).r > 240);
    assert(layer->Grid().GetPixel(59, 20).b > 240);
    assert(layer->Grid().GetPixel(5, 20) == Color32::Transparent());

    canvas.GetSelection().Clear();
    GradientTool::Apply(
        canvas,
        Vec2(50.0, 50.0),
        Vec2(80.0, 50.0),
        Color32(255, 255, 255, 255),
        Color32(0, 0, 0, 255),
        GradientType::Radial);
    assert(layer->Grid().GetPixel(50, 50).r > 240);
    assert(layer->Grid().GetPixel(95, 50).r < 20);
}

void TestSelectionToolRectFillAndClear() {
    std::cout << "[Teste 3] Testando SelectionTool (Rect, FillSelection, ClearSelectedPixels)..." << std::endl;
    Canvas canvas(128, 128, 300.0);
    Layer* layer = canvas.ActiveLayer();
    assert(layer);

    SelectionTool sel_tool;
    sel_tool.Begin(ToolId::SelectRect, Vec2(20.0, 20.0), canvas);
    sel_tool.Update(ToolId::SelectRect, Vec2(60.0, 50.0));
    sel_tool.End(ToolId::SelectRect, Vec2(60.0, 50.0), canvas);

    assert(canvas.GetSelection().HasSelection());
    assert(canvas.GetSelection().IsSelected(40, 35));
    assert(!canvas.GetSelection().IsSelected(5, 5));

    SelectionTool::FillSelection(canvas, Color32(40, 200, 90, 255));
    assert(layer->Grid().GetPixel(40, 35) == Color32(40, 200, 90, 255));
    assert(layer->Grid().GetPixel(10, 10) == Color32::Transparent());

    SelectionTool::ClearSelectedPixels(canvas);
    assert(layer->Grid().GetPixel(40, 35) == Color32::Transparent());
}

void TestTransformToolConfirmAndCancel() {
    std::cout << "[Teste 4] Testando TransformTool (Scale/Move, Rotate, Flip, Cancel e Confirm)..." << std::endl;
    Canvas canvas(128, 128, 300.0);
    Layer* layer = canvas.ActiveLayer();
    assert(layer);

    for (int y = 20; y < 80; ++y) {
        for (int x = 20; x < 80; ++x) {
            layer->Grid().SetPixel(x, y, Color32(200, 100, 50, 255));
        }
    }

    TransformTool tool;
    tool.Begin(canvas);
    assert(tool.IsActive());
    const QRectF initial_box = tool.GetBoundingBox();
    assert(initial_box.width() >= 59.0 && initial_box.height() >= 59.0);

    tool.FlipH();
    tool.RotateDegrees(90.0);
    assert(tool.MousePress(Vec2(50.0, 50.0)));
    assert(tool.MouseMove(Vec2(80.0, 70.0), false));
    tool.MouseRelease();

    const RectI cancel_dirty = tool.Cancel(canvas);
    assert(!cancel_dirty.IsEmpty() || !tool.IsActive());
    assert(!tool.IsActive());
    assert(layer->Grid().GetPixel(25, 25) == Color32(200, 100, 50, 255));

    tool.Begin(canvas);
    assert(tool.MousePress(Vec2(50.0, 50.0)));
    assert(tool.MouseMove(Vec2(90.0, 90.0), false));
    tool.MouseRelease();
    const RectI confirm_dirty = tool.Confirm(canvas);
    assert(!confirm_dirty.IsEmpty());
    assert(!tool.IsActive());
    assert(layer->Grid().GetPixel(25, 25) == Color32::Transparent());
    assert(layer->Grid().GetPixel(90, 90).a > 200);
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    TestBucketTool();
    TestGradientTool();
    TestSelectionToolRectFillAndClear();
    TestTransformToolConfirmAndCancel();

    std::cout << "Todos os testes de ToolsSuite passaram com sucesso!" << std::endl;
    return 0;
}
