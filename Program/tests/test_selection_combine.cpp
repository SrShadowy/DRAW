#include "../src/core/canvas/canvas.hpp"
#include "../src/core/selection/selection.hpp"
#include "../src/core/selection/selection_outline.hpp"
#include "../src/tools/selection_tool.hpp"
#include <cstdlib>
#include <iostream>
#include <cassert>

using namespace Draw;

namespace {

constexpr int32_t kCanvasW = 600;
constexpr int32_t kCanvasH = 400;

Selection MakeRect(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    Selection sel;
    sel.SelectRect(RectI(x0, y0, x1, y1));
    return sel;
}

} // namespace

static void TestAddDisjointRects() {
    std::cout << "[Test 1] Adicionar dois retângulos separados..." << std::endl;
    Selection sel = MakeRect(10, 10, 50, 50);
    sel.Combine(MakeRect(300, 200, 340, 260), SelectionCombineMode::Add, kCanvasW, kCanvasH);

    assert(sel.Kind() == SelectionKind::Mask);
    assert(sel.IsSelected(10, 10));
    assert(sel.IsSelected(49, 49));
    assert(sel.IsSelected(300, 200));
    assert(sel.IsSelected(339, 259));
    assert(!sel.IsSelected(100, 100));
    assert(!sel.IsSelected(50, 50));
    assert(sel.Bounds().x0 == 10 && sel.Bounds().y0 == 10);
    assert(sel.Bounds().x1 == 340 && sel.Bounds().y1 == 260);
}

static void TestSubtractHole() {
    std::cout << "[Test 2] Subtrair um furo do meio..." << std::endl;
    Selection sel = MakeRect(0, 0, 300, 300);
    sel.Combine(MakeRect(100, 100, 200, 200), SelectionCombineMode::Subtract, kCanvasW, kCanvasH);

    assert(sel.IsSelected(0, 0));
    assert(sel.IsSelected(99, 150));
    assert(sel.IsSelected(200, 150));
    assert(!sel.IsSelected(100, 100));
    assert(!sel.IsSelected(150, 150));
    assert(!sel.IsSelected(199, 199));
    assert(sel.Bounds().x1 == 300 && sel.Bounds().y1 == 300);
}

static void TestSubtractEverythingClears() {
    std::cout << "[Test 3] Subtrair tudo zera a seleção..." << std::endl;
    Selection sel = MakeRect(20, 20, 80, 80);
    sel.Combine(MakeRect(0, 0, 100, 100), SelectionCombineMode::Subtract, kCanvasW, kCanvasH);
    assert(!sel.HasSelection());
}

static void TestEmptyBaseAndStroke() {
    std::cout << "[Test 4] Combinações com seleção vazia..." << std::endl;
    Selection none;
    none.Combine(MakeRect(10, 10, 20, 20), SelectionCombineMode::Subtract, kCanvasW, kCanvasH);
    assert(!none.HasSelection());

    none.Combine(MakeRect(10, 10, 20, 20), SelectionCombineMode::Add, kCanvasW, kCanvasH);
    assert(none.Kind() == SelectionKind::Rect);
    assert(none.IsSelected(15, 15));

    Selection base = MakeRect(10, 10, 20, 20);
    base.Combine(Selection(), SelectionCombineMode::Add, kCanvasW, kCanvasH);
    assert(base.Kind() == SelectionKind::Rect);
    base.Combine(Selection(), SelectionCombineMode::Subtract, kCanvasW, kCanvasH);
    assert(base.Kind() == SelectionKind::Rect);
}

static void TestAddAcrossTileBoundary() {
    std::cout << "[Test 5] Adicionar atravessando borda de ladrilho..." << std::endl;
    Selection sel = MakeRect(250, 250, 262, 262);
    sel.Combine(MakeRect(255, 0, 258, 400), SelectionCombineMode::Add, kCanvasW, kCanvasH);
    assert(sel.IsSelected(255, 0));
    assert(sel.IsSelected(257, 399));
    assert(sel.IsSelected(250, 250));
    assert(sel.IsSelected(261, 261));
    assert(!sel.IsSelected(262, 262));
    assert(!sel.IsSelected(254, 100));
}

static void TestToolModes() {
    std::cout << "[Test 6] SelectionTool respeita substituir/adicionar/subtrair..." << std::endl;
    Canvas canvas(kCanvasW, kCanvasH);
    SelectionTool tool;

    tool.Begin(ToolId::SelectRect, Vec2(0, 0), canvas);
    tool.End(ToolId::SelectRect, Vec2(100, 100), canvas);
    assert(canvas.GetSelection().Kind() == SelectionKind::Rect);

    tool.Begin(ToolId::SelectRect, Vec2(200, 0), canvas,
               SelectionTool::kDefaultWandTolerance, SelectionCombineMode::Add);
    tool.End(ToolId::SelectRect, Vec2(300, 100), canvas);
    assert(canvas.GetSelection().IsSelected(50, 50));
    assert(canvas.GetSelection().IsSelected(250, 50));

    tool.Begin(ToolId::SelectRect, Vec2(40, 40), canvas,
               SelectionTool::kDefaultWandTolerance, SelectionCombineMode::Subtract);
    tool.End(ToolId::SelectRect, Vec2(60, 60), canvas);
    assert(!canvas.GetSelection().IsSelected(50, 50));
    assert(canvas.GetSelection().IsSelected(10, 10));
    assert(canvas.GetSelection().IsSelected(250, 50));

    tool.Begin(ToolId::SelectRect, Vec2(400, 300), canvas);
    tool.End(ToolId::SelectRect, Vec2(420, 320), canvas);
    assert(canvas.GetSelection().Kind() == SelectionKind::Rect);
    assert(!canvas.GetSelection().IsSelected(10, 10));
    assert(canvas.GetSelection().IsSelected(410, 310));
}

static void TestWandAdd() {
    std::cout << "[Test 7] Varinha com adição soma à seleção existente..." << std::endl;
    Canvas canvas(kCanvasW, kCanvasH);
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);
    const Color32 red(255, 0, 0, 255);
    for (int32_t y = 100; y < 200; ++y) {
        for (int32_t x = 100; x < 200; ++x) {
            layer->Grid().SetPixel(x, y, red);
        }
    }

    canvas.GetSelection().SelectRect(RectI(0, 0, 10, 10));
    SelectionTool tool;
    tool.Begin(ToolId::SelectWand, Vec2(150, 150), canvas,
               SelectionTool::kDefaultWandTolerance, SelectionCombineMode::Add);
    assert(canvas.GetSelection().IsSelected(5, 5));
    assert(canvas.GetSelection().IsSelected(150, 150));
    assert(!canvas.GetSelection().IsSelected(50, 50));
}

static void TestToolEdgeCasesKeepBehavior() {
    std::cout << "[Test 10] Casos-limite da ferramenta preservam o comportamento..." << std::endl;
    Canvas canvas(kCanvasW, kCanvasH);
    Layer* layer = canvas.ActiveLayer();
    assert(layer != nullptr);
    SelectionTool tool;
    const RectI original(10, 10, 60, 60);

    // Varinha em camada invisível mantém a seleção, em qualquer modo
    layer->SetVisible(false);
    const SelectionCombineMode modes[] = {
        SelectionCombineMode::Replace, SelectionCombineMode::Add, SelectionCombineMode::Subtract};
    for (const SelectionCombineMode mode : modes) {
        canvas.GetSelection().SelectRect(original);
        tool.Begin(ToolId::SelectWand, Vec2(30, 30), canvas, SelectionTool::kDefaultWandTolerance, mode);
        assert(canvas.GetSelection().Kind() == SelectionKind::Rect);
        assert(canvas.GetSelection().Bounds().x0 == original.x0);
        assert(canvas.GetSelection().Bounds().x1 == original.x1);
    }
    layer->SetVisible(true);

    // Varinha fora do canvas também mantém a seleção
    canvas.GetSelection().SelectRect(original);
    tool.Begin(ToolId::SelectWand, Vec2(-5, -5), canvas);
    assert(canvas.GetSelection().Kind() == SelectionKind::Rect);

    // Clique sem arrastar com retângulo: substituir limpa; adicionar/subtrair não mexe
    canvas.GetSelection().SelectRect(original);
    tool.Begin(ToolId::SelectRect, Vec2(200, 200), canvas,
               SelectionTool::kDefaultWandTolerance, SelectionCombineMode::Add);
    tool.End(ToolId::SelectRect, Vec2(200, 200), canvas);
    assert(canvas.GetSelection().Kind() == SelectionKind::Rect);
    tool.Begin(ToolId::SelectRect, Vec2(200, 200), canvas);
    tool.End(ToolId::SelectRect, Vec2(200, 200), canvas);
    assert(!canvas.GetSelection().HasSelection());

    // Laço com menos de 3 pontos não mexe na seleção
    canvas.GetSelection().SelectRect(original);
    tool.Begin(ToolId::SelectLasso, Vec2(100, 100), canvas);
    tool.End(ToolId::SelectLasso, Vec2(101, 100), canvas);
    assert(canvas.GetSelection().Kind() == SelectionKind::Rect);
    assert(canvas.GetSelection().Bounds().x0 == original.x0);
}

static int64_t OutlineLength(const std::vector<OutlineSegment>& segs) {
    int64_t total = 0;
    for (const auto& s : segs) {
        assert(s.x0 == s.x1 || s.y0 == s.y1);
        total += std::abs(s.x1 - s.x0) + std::abs(s.y1 - s.y0);
    }
    return total;
}

static void TestOutline() {
    std::cout << "[Test 8] Contorno: retângulo, máscara com furo e união de trechos..." << std::endl;
    Selection rect = MakeRect(10, 20, 110, 70);
    const auto rect_outline = BuildSelectionOutline(rect);
    assert(rect_outline.size() == 4);
    assert(OutlineLength(rect_outline) == 2 * (100 + 50));

    // Quadrado 300x300 (atravessa a borda de ladrilho em 256) com furo 100x100 no meio
    Selection holed = MakeRect(0, 0, 300, 300);
    holed.Combine(MakeRect(100, 100, 200, 200), SelectionCombineMode::Subtract, kCanvasW, kCanvasH);
    const auto holed_outline = BuildSelectionOutline(holed);
    assert(OutlineLength(holed_outline) == 4 * 300 + 4 * 100);
    // Trechos colineares unidos: 4 lados externos + 4 do furo
    assert(holed_outline.size() == 8);

    // Encadeado: 2 contornos fechados (borda externa e furo), cada um voltando ao ponto inicial
    const auto contours = BuildSelectionContours(holed);
    assert(contours.size() == 2);
    for (const auto& c : contours) {
        assert(c.size() == 5);
        assert(c.front().x == c.back().x && c.front().y == c.back().y);
    }

    Selection none;
    assert(BuildSelectionOutline(none).empty());
    assert(BuildSelectionContours(none).empty());
}

static void TestRevisionChanges() {
    std::cout << "[Test 9] Revision muda a cada mutação..." << std::endl;
    Selection sel;
    const uint64_t r0 = sel.Revision();
    sel.SelectRect(RectI(0, 0, 10, 10));
    const uint64_t r1 = sel.Revision();
    assert(r1 != r0);
    sel.Translate(5, 5);
    const uint64_t r2 = sel.Revision();
    assert(r2 != r1);
    sel.Combine(MakeRect(50, 50, 60, 60), SelectionCombineMode::Add, kCanvasW, kCanvasH);
    const uint64_t r3 = sel.Revision();
    assert(r3 != r2);
    sel.Clear();
    assert(sel.Revision() != r3);

    Selection other;
    other.SelectRect(RectI(0, 0, 10, 10));
    assert(other.Revision() != r1);
}

int main(int, char**) {
    TestAddDisjointRects();
    TestSubtractHole();
    TestSubtractEverythingClears();
    TestEmptyBaseAndStroke();
    TestAddAcrossTileBoundary();
    TestToolModes();
    TestWandAdd();
    TestOutline();
    TestRevisionChanges();
    TestToolEdgeCasesKeepBehavior();
    std::cout << "SelectionCombine: todos os testes passaram." << std::endl;
    return 0;
}
