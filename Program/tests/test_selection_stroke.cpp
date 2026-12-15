// Caneta e borracha de seleção, núcleo: o traço de espessura fixa vira seleção de borda dura.
#include "../src/core/selection/selection_stroke.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kCanvas = 600;     // mais de dois ladrilhos de lado
constexpr double kDiameter = 20;

void TestSinglePointIsDisc() {
    std::cout << "[1] um ponto vira um disco de borda dura\n";
    const Selection sel = SelectionFromStroke({Vec2(100, 100)}, kDiameter, kCanvas, kCanvas);
    assert(sel.HasSelection() && sel.Kind() == SelectionKind::Mask);
    assert(sel.IsSelected(100, 100));
    assert(sel.IsSelected(108, 100) && !sel.IsSelected(111, 100));     // raio 10: dentro e fora
    assert(sel.IsSelected(106, 106) && !sel.IsSelected(108, 108));     // na diagonal, redondo (não quadrado)
    assert(sel.Bounds().x0 == 90 && sel.Bounds().x1 == 110);           // caixa justa, semiaberta
    assert(sel.Bounds().y0 == 90 && sel.Bounds().y1 == 110);
}

void TestSegmentAcrossTiles() {
    std::cout << "[2] um segmento que cruza ladrilhos vira uma faixa continua\n";
    const Selection sel = SelectionFromStroke({Vec2(50, 300), Vec2(550, 300)}, kDiameter, kCanvas, kCanvas);
    for (int x = 50; x <= 550; x += 10) {
        assert(sel.IsSelected(x, 300));                                // sem buraco na emenda de ladrilho
        assert(sel.IsSelected(x, 291) && sel.IsSelected(x, 308));
        assert(!sel.IsSelected(x, 288) && !sel.IsSelected(x, 311));
    }
    assert(sel.IsSelected(41, 300) && !sel.IsSelected(38, 300));       // ponta redonda
}

void TestClampedToCanvas() {
    std::cout << "[3] o traco e limitado ao canvas; todo fora = sem selecao\n";
    const Selection edge = SelectionFromStroke({Vec2(-5, 5), Vec2(5, -5)}, kDiameter, kCanvas, kCanvas);
    assert(edge.HasSelection());
    assert(edge.Bounds().x0 == 0 && edge.Bounds().y0 == 0);
    assert(edge.IsSelected(0, 0));

    assert(!SelectionFromStroke({Vec2(-200, -200), Vec2(-100, -150)}, kDiameter, kCanvas, kCanvas).HasSelection());
    assert(!SelectionFromStroke({}, kDiameter, kCanvas, kCanvas).HasSelection());
}

void TestMinimumDiameter() {
    std::cout << "[4] espessura minima: pelo menos o pixel sob a ponta\n";
    const Selection sel = SelectionFromStroke({Vec2(10.5, 10.5)}, 0, kCanvas, kCanvas);
    assert(sel.HasSelection() && sel.IsSelected(10, 10));
    assert(sel.Bounds().Width() == 1 && sel.Bounds().Height() == 1);
}

void TestAddAndSubtract() {
    std::cout << "[5] somar e tirar da selecao existente\n";
    Selection selection;
    selection.SelectRect(RectI(100, 100, 200, 200));
    const Selection stroke = SelectionFromStroke({Vec2(150, 150), Vec2(300, 150)}, kDiameter, kCanvas, kCanvas);

    Selection added = selection;
    added.Combine(stroke, SelectionCombineMode::Add, kCanvas, kCanvas);
    assert(added.IsSelected(110, 110) && added.IsSelected(290, 150) && !added.IsSelected(290, 180));

    Selection erased = selection;
    erased.Combine(stroke, SelectionCombineMode::Subtract, kCanvas, kCanvas);
    assert(erased.IsSelected(110, 110) && !erased.IsSelected(160, 150) && !erased.IsSelected(290, 150));

    Selection nothing;                                                 // sem seleção: tirar não faz nada
    nothing.Combine(stroke, SelectionCombineMode::Subtract, kCanvas, kCanvas);
    assert(!nothing.HasSelection());
}

} // namespace

int main(int, char**) {
    TestSinglePointIsDisc();
    TestSegmentAcrossTiles();
    TestClampedToCanvas();
    TestMinimumDiameter();
    TestAddAndSubtract();
    std::cout << "OK\n";
    return 0;
}
