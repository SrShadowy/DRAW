// F63 — preenchimento por laço ("Forma à mão" do balde): a forma desenhada já sai preenchida, com borda
// suave; sem borda suave, os mesmos pixels de "laço de seleção + Preencher Seleção"; um Ctrl+Z.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/io/user_settings_bucket_io.hpp"
#include "../src/render/renderer.hpp"
#include "../src/tools/bucket_tool.hpp"
#include "../src/tools/gradient_tool.hpp"
#include "../src/tools/polygon_coverage.hpp"
#include "../src/tools/selection_tool.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/tool_panels/tool_panel_sections.hpp"
#include "canvas_pixel_hash.hpp"

#include <QApplication>
#include <QComboBox>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <sstream>
#include <vector>

using namespace Draw;
using Draw::TestHash::HashCanvasPixels;

namespace {

const Color32 kRed(220, 30, 30, 255);
constexpr int32_t kWidth = 200;
constexpr int32_t kHeight = 120;

// Estrela de cinco pontas, com vértices fora da grade de pixels (bordas inclinadas e côncavas).
std::vector<Vec2> Star() {
    constexpr double kPi = 3.14159265358979323846;
    constexpr int kTips = 5;
    std::vector<Vec2> pts;
    for (int i = 0; i < kTips * 2; ++i) {
        const double r = (i % 2 == 0) ? 50.3 : 21.7;
        const double a = -kPi / 2 + i * kPi / kTips;
        pts.emplace_back(100.25 + r * std::cos(a), 60.4 + r * std::sin(a));
    }
    return pts;
}

uint8_t AlphaAt(const Canvas& c, int x, int y) {
    return c.ActiveLayer()->Grid().GetPixel(x, y).a;
}

void TestHardEdgeMatchesSelectionFill() {
    std::cout << "[Teste 1] Sem borda suave = laco de selecao + Preencher Selecao (hash)\n";
    Canvas shape(kWidth, kHeight, 300.0);
    BucketTool::FillShape(shape, Star(), kRed, /*antialias=*/false);

    Canvas selection(kWidth, kHeight, 300.0);
    selection.GetSelection().SelectPolygon(Star(), kWidth, kHeight);
    SelectionTool::FillSelection(selection, kRed);
    selection.GetSelection().Clear();

    assert(HashCanvasPixels(shape) == HashCanvasPixels(selection));
    assert(AlphaAt(shape, 100, 60) == 255);
}

void TestSmoothEdge() {
    std::cout << "[Teste 2] Borda suave: miolo cheio, borda parcial, fora intocado, area certa\n";
    // Quadrado com bordas em meio pixel: a coluna 10 e a linha 20 ficam com metade da cobertura.
    Canvas c(kWidth, kHeight, 300.0);
    BucketTool::FillShape(c, {Vec2(10.5, 20.5), Vec2(60.5, 20.5), Vec2(60.5, 70.5), Vec2(10.5, 70.5)}, kRed, true);
    assert(c.ActiveLayer()->Grid().GetPixel(30, 40) == kRed);
    assert(AlphaAt(c, 10, 40) == 128 && AlphaAt(c, 60, 40) == 128);
    assert(AlphaAt(c, 30, 20) == 128 && AlphaAt(c, 30, 70) == 128);
    assert(AlphaAt(c, 10, 20) == 64);   // canto: um quarto
    assert(AlphaAt(c, 9, 40) == 0 && AlphaAt(c, 61, 40) == 0 && AlphaAt(c, 30, 19) == 0);

    // Quadrado na grade: nenhum pixel parcial.
    Canvas grid(kWidth, kHeight, 300.0);
    BucketTool::FillShape(grid, {Vec2(10, 20), Vec2(60, 20), Vec2(60, 70), Vec2(10, 70)}, kRed, true);
    assert(AlphaAt(grid, 10, 20) == 255 && AlphaAt(grid, 59, 69) == 255);
    assert(AlphaAt(grid, 9, 20) == 0 && AlphaAt(grid, 60, 20) == 0 && AlphaAt(grid, 10, 70) == 0);

    // Triângulo inclinado: a soma das coberturas bate com a área (meio por cento).
    Canvas tri(kWidth, kHeight, 300.0);
    const std::vector<Vec2> t{Vec2(12.3, 8.9), Vec2(181.7, 40.2), Vec2(55.1, 111.6)};
    BucketTool::FillShape(tri, t, kRed, true);
    const double area = std::abs((t[1].x - t[0].x) * (t[2].y - t[0].y) - (t[2].x - t[0].x) * (t[1].y - t[0].y)) / 2;
    double sum = 0;
    bool has_partial = false;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const uint8_t a = AlphaAt(tri, x, y);
            sum += a / 255.0;
            has_partial = has_partial || (a > 0 && a < 255);
        }
    }
    assert(has_partial);
    assert(std::abs(sum - area) < area * 0.005);

    // Mesmo laço, mesmos bytes.
    Canvas again(kWidth, kHeight, 300.0);
    BucketTool::FillShape(again, t, kRed, true);
    assert(HashCanvasPixels(again) == HashCanvasPixels(tri));
}

void TestTransparentErases() {
    std::cout << "[Teste 3] Cor transparente apaga, com a borda apagando em proporcao\n";
    Canvas c(kWidth, kHeight, 300.0);
    BucketTool::FillShape(c, {Vec2(0, 0), Vec2(200, 0), Vec2(200, 120), Vec2(0, 120)}, kRed, true);
    BucketTool::FillShape(c, {Vec2(10.5, 20), Vec2(60.5, 20), Vec2(60.5, 70), Vec2(10.5, 70)},
                          Color32::Transparent(), true);
    assert(AlphaAt(c, 30, 40) == 0);
    assert(AlphaAt(c, 10, 40) == 127 || AlphaAt(c, 10, 40) == 128);
    assert(c.ActiveLayer()->Grid().GetPixel(10, 40).r == kRed.r);
    assert(c.ActiveLayer()->Grid().GetPixel(5, 40) == kRed);
}

void TestRespectsSelectionAndLocks() {
    std::cout << "[Teste 4] Selecao, camada bloqueada e transparencia bloqueada\n";
    const std::vector<Vec2> square{Vec2(10.5, 20.5), Vec2(60.5, 20.5), Vec2(60.5, 70.5), Vec2(10.5, 70.5)};
    Canvas sel(kWidth, kHeight, 300.0);
    sel.GetSelection().SelectRect(RectI(0, 0, 35, kHeight));
    BucketTool::FillShape(sel, square, kRed, true);
    assert(AlphaAt(sel, 30, 40) == 255 && AlphaAt(sel, 40, 40) == 0);

    Canvas locked(kWidth, kHeight, 300.0);
    locked.ActiveLayer()->SetLocked(true);
    assert(BucketTool::FillShape(locked, square, kRed, true).IsEmpty());
    // Travar só a pasta em volta vale o mesmo, para o balde, o degradê, preencher e limpar.
    Canvas inside(kWidth, kHeight, 300.0);
    Layer& layer = *inside.ActiveLayer();
    layer.Grid().SetPixel(5, 5, kRed);
    Layer& folder = *inside.AddFolder("Travada");
    layer.SetParentFolderId(folder.Id());
    inside.SetActiveLayerIndex(static_cast<size_t>(inside.FindLayerIndexById(layer.Id())));
    folder.SetLocked(true);
    const auto before = HashCanvasPixels(inside);
    assert(BucketTool::FillShape(inside, square, kRed, true).IsEmpty());
    assert(GradientTool::Apply(inside, Vec2(0, 0), Vec2(50, 50), kRed, kRed, GradientType::Linear).IsEmpty());
    assert(SelectionTool::FillSelection(inside, kRed).IsEmpty());
    assert(SelectionTool::ClearSelectedPixels(inside).IsEmpty());
    assert(HashCanvasPixels(inside) == before);
    folder.SetLocked(false);
    assert(!BucketTool::FillShape(inside, square, kRed, true).IsEmpty());

    Canvas alpha(kWidth, kHeight, 300.0);
    alpha.ActiveLayer()->Grid().SetPixel(30, 40, Color32(0, 0, 255, 255));
    alpha.ActiveLayer()->SetLockTransparency(true);
    BucketTool::FillShape(alpha, square, kRed, true);
    assert(alpha.ActiveLayer()->Grid().GetPixel(30, 40) == kRed);
    assert(AlphaAt(alpha, 31, 40) == 0);
}

void TestGestureSetting() {
    std::cout << "[Teste 5] O modo Forma e gravado e lido de volta\n";
    BucketSettings saved;
    saved.gesture = BucketGesture::Shape;
    std::ostringstream out;
    UserSettingsBucketIO::Write(out, saved);
    const std::string bytes = out.str();
    BucketSettings read;
    assert(UserSettingsBucketIO::Read(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), read));
    assert(read.gesture == BucketGesture::Shape);
}

void TestShapeGesture() {
    std::cout << "[Teste 6] Forma a mao com o mouse: preenche ao soltar, um Ctrl+Z\n";
    auto canvas = std::make_shared<Canvas>(kWidth, kHeight, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    CanvasWidget widget(canvas, engine, renderer);
    widget.resize(600, 400);
    widget.show();
    QApplication::processEvents();
    widget.SetActiveTool(ToolId::Bucket);
    engine.SetActiveColor(kRed);
    BucketSettings options;
    options.gesture = BucketGesture::Shape;
    widget.SetBucketOptions(options);
    const uint64_t before = HashCanvasPixels(*canvas);

    const Vec2 center(widget.width() * 0.5, widget.height() * 0.5);
    const auto send = [&](QEvent::Type type, Vec2 c, Qt::MouseButtons buttons) {
        const Vec2 s = widget.CanvasToScreen(c, center);
        const QPointF p(s.x, s.y);
        QMouseEvent ev(type, p, p, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&widget, &ev);
    };
    const std::vector<Vec2> path{Vec2(20, 20), Vec2(120, 25), Vec2(110, 100), Vec2(25, 90)};
    send(QEvent::MouseButtonPress, path.front(), Qt::LeftButton);
    for (size_t i = 1; i < path.size(); ++i) {
        for (int k = 1; k <= 8; ++k) {
            const double t = k / 8.0;
            send(QEvent::MouseMove, Vec2(path[i - 1].x + (path[i].x - path[i - 1].x) * t,
                                         path[i - 1].y + (path[i].y - path[i - 1].y) * t), Qt::LeftButton);
        }
    }
    assert(HashCanvasPixels(*canvas) == before);   // só pinta ao soltar
    send(QEvent::MouseButtonRelease, path.back(), Qt::NoButton);
    QApplication::processEvents();

    assert(canvas->ActiveLayer()->Grid().GetPixel(60, 55) == kRed);
    assert(AlphaAt(*canvas, 150, 55) == 0);
    assert(widget.History().UndoSteps() == 1);
    widget.Undo();
    assert(HashCanvasPixels(*canvas) == before);
}

void TestPanelHidesDetectOptions() {
    std::cout << "[Teste 7] Painel: no modo Forma as opcoes de deteccao somem\n";
    QWidget owner;
    auto* layout = new QVBoxLayout(&owner);
    const ToolPanelSections::BucketControls controls =
        ToolPanelSections::BuildBucketOptions(&owner, layout, [] {});
    BucketSettings settings;
    settings.gesture = BucketGesture::Shape;
    controls.Sync(settings);
    assert(!controls.detect_box->isVisibleTo(controls.container));
    assert(controls.Read().gesture == BucketGesture::Shape);
    settings.gesture = BucketGesture::Lasso;
    controls.Sync(settings);
    assert(controls.detect_box->isVisibleTo(controls.container));
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestHardEdgeMatchesSelectionFill();
    TestSmoothEdge();
    TestTransparentErases();
    TestRespectsSelectionAndLocks();
    TestGestureSetting();
    TestShapeGesture();
    TestPanelHidesDetectOptions();
    std::cout << "OK\n";
    return 0;
}
