// F58 (borda do Ctrl+T) — escalar e girar não podem mudar a COR da borda, só o alfa: a cor do pixel
// transparente vizinho não entra na mistura. Vale para o resultado, para a prévia e para o grupo.
#include "../src/core/base/types.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/tools/transform_tool.hpp"
#include <QApplication>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kCanvasSide = 600;
constexpr int kCenter = 300;
constexpr double kRadius = 80.0;
constexpr double kSoftEdgePx = 24.0;   // queda do alfa na borda do disco macio
constexpr int kOpaque = 255;
constexpr Color32 kInk(230, 60, 40);
constexpr int kColorTolerance = 2;     // arredondamento da reamostragem
// Quase transparente (alfa abaixo de 8 em 255), a cor vem de poucos níveis e arredonda mais (medido: 4).
constexpr int kFaintAlpha = 8;
constexpr int kFaintTolerance = 6;
// Com alfa muito baixo a tela não distingue a cor, e a prévia (8 bits pré-multiplicados) a arredonda.
constexpr int kPreviewMinAlpha = 64;
constexpr int kPreviewTolerance = 4;

using Deform = std::function<void(TransformTool&)>;

void PaintDisc(Layer& layer, double softness, const Color32& ink) {
    const int reach = static_cast<int>(kRadius) + 1;
    for (int y = kCenter - reach; y <= kCenter + reach; ++y) {
        for (int x = kCenter - reach; x <= kCenter + reach; ++x) {
            const double inside = kRadius - std::hypot(x - kCenter, y - kCenter);
            const double alpha = softness > 0 ? std::clamp(inside / softness, 0.0, 1.0) : (inside > 0 ? 1.0 : 0.0);
            const int a = static_cast<int>(std::lround(alpha * kOpaque));
            if (a > 0) {
                layer.Grid().SetPixel(x, y, Color32(ink.r, ink.g, ink.b, static_cast<uint8_t>(a)));
            }
        }
    }
    layer.BumpRevision();
}

[[nodiscard]] int ColorError(int r, int g, int b) {
    return std::max({std::abs(r - kInk.r), std::abs(g - kInk.g), std::abs(b - kInk.b)});
}

struct Edge {
    int worst = 0;      // maior desvio de cor
    int worst_alpha = 0;   // alfa do pixel desse desvio
    int partial = 0;    // pixels semitransparentes (sem eles o teste não prova nada)
};

// Confere a cor de cada pixel com tinta e devolve o pior caso, para a saída do teste.
[[nodiscard]] Edge MeasureLayer(const Layer& layer) {
    Edge edge;
    for (int y = 0; y < kCanvasSide; ++y) {
        for (int x = 0; x < kCanvasSide; ++x) {
            const Color32 c = layer.Grid().GetPixel(x, y);
            if (c.a == 0) {
                continue;
            }
            const int error = ColorError(c.r, c.g, c.b);
            assert(error <= (c.a < kFaintAlpha ? kFaintTolerance : kColorTolerance));
            if (error > edge.worst) {
                edge.worst = error;
                edge.worst_alpha = c.a;
            }
            edge.partial += c.a < kOpaque ? 1 : 0;
        }
    }
    return edge;
}

// A prévia pintada sobre branco: a cor certa é a mistura comum da tinta com o papel.
[[nodiscard]] int MeasurePreview(TransformTool& tool, const Canvas& canvas, const Layer& confirmed) {
    int worst = 0;
    QImage shot(kCanvasSide, kCanvasSide, QImage::Format_ARGB32_Premultiplied);
    shot.fill(Qt::white);
    {
        QPainter painter(&shot);
        tool.DrawOverlay(painter, canvas);
    }
    // Só o miolo do disco: as linhas do quadro e as alças ficam fora dele.
    const int half = static_cast<int>(kRadius / 2);
    for (int y = kCenter - half; y < kCenter + half; ++y) {
        for (int x = kCenter - half; x < kCenter + half; ++x) {
            const Color32 c = confirmed.Grid().GetPixel(x, y);
            if (c.a < kPreviewMinAlpha) {
                continue;
            }
            const auto over_white = [&](int channel) {
                return (channel * c.a + kOpaque * (kOpaque - c.a)) / kOpaque;
            };
            const QColor seen = shot.pixelColor(x, y);
            worst = std::max({worst, std::abs(seen.red() - over_white(c.r)), std::abs(seen.green() - over_white(c.g)),
                              std::abs(seen.blue() - over_white(c.b))});
        }
    }
    return worst;
}

void Scale(TransformTool& tool, double factor) {
    const QRectF box = tool.GetBoundingBox();
    const Vec2 grip(box.right(), box.bottom());
    const bool pressed = tool.MousePress(grip);
    assert(pressed);
    tool.MouseMove(Vec2(box.left() + box.width() * factor, box.top() + box.height() * factor), false, false);
    tool.MouseRelease();
}

const std::vector<std::pair<const char*, Deform>>& Deforms() {
    static const std::vector<std::pair<const char*, Deform>> all = {
        {"ampliar 1,6x", [](TransformTool& t) { Scale(t, 1.6); }},
        {"reduzir 0,4x", [](TransformTool& t) { Scale(t, 0.4); }},
        {"girar 30", [](TransformTool& t) { t.RotateDegrees(30); }},
        {"girar 45 e reduzir", [](TransformTool& t) { Scale(t, 0.7); t.RotateDegrees(45); }},
    };
    return all;
}

void TestEdgeKeepsColor(double softness, bool group) {
    for (const auto& [name, deform] : Deforms()) {
        Canvas canvas(kCanvasSide, kCanvasSide, 300.0);
        Layer* layer = canvas.GetLayer(0);
        PaintDisc(*layer, softness, kInk);
        TransformTool tool;
        tool.SetViewZoom(1.0);
        if (group) {
            tool.BeginGroup(canvas, {layer->Id()});
        } else {
            tool.Begin(canvas);
        }
        assert(tool.IsActive());
        deform(tool);
        (void)tool.Confirm(canvas);
        const Edge edge = MeasureLayer(*layer);
        std::cout << "    " << name << ": desvio de cor " << edge.worst << " (alfa " << edge.worst_alpha
                  << "), pixels de borda " << edge.partial << std::endl;
        assert(edge.partial > 0);
    }
}

// Mover sem deformar não reamostra: os mesmos bytes, só que em outro lugar.
void TestPlainMoveIsExact() {
    Canvas canvas(kCanvasSide, kCanvasSide, 300.0);
    Layer* layer = canvas.GetLayer(0);
    PaintDisc(*layer, kSoftEdgePx, kInk);
    Canvas before(kCanvasSide, kCanvasSide, 300.0);
    PaintDisc(*before.GetLayer(0), kSoftEdgePx, kInk);
    constexpr int kStep = 7;
    TransformTool tool;
    tool.Begin(canvas);
    for (int i = 0; i < kStep; ++i) {   // N toques de seta = N px, com os mesmos pixels (F36a)
        const bool nudged = tool.Nudge(1, 0);
        assert(nudged);
    }
    (void)tool.Confirm(canvas);
    for (int y = 0; y < kCanvasSide; ++y) {
        for (int x = kStep; x < kCanvasSide; ++x) {
            assert(layer->Grid().GetPixel(x, y) == before.GetLayer(0)->Grid().GetPixel(x - kStep, y));
        }
    }
}

// O que se vê durante o gesto é o que fica: tinta semitransparente com a cor certa na prévia.
void TestPreviewMatchesResult() {
    constexpr double kWide = kRadius * 2;   // o disco inteiro semitransparente
    Canvas canvas(kCanvasSide, kCanvasSide, 300.0);
    Layer* layer = canvas.GetLayer(0);
    PaintDisc(*layer, kWide, kInk);
    TransformTool tool;
    tool.Begin(canvas);
    Canvas same(kCanvasSide, kCanvasSide, 300.0);
    PaintDisc(*same.GetLayer(0), kWide, kInk);
    const int worst = MeasurePreview(tool, canvas, *same.GetLayer(0));
    std::cout << "    prévia: desvio " << worst << "\n";
    assert(worst <= kPreviewTolerance);
    (void)tool.Cancel(canvas);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    std::cout << "[1] borda dura...\n";
    TestEdgeKeepsColor(0, false);
    std::cout << "[2] borda macia...\n";
    TestEdgeKeepsColor(kSoftEdgePx, false);
    std::cout << "[3] em várias camadas...\n";
    TestEdgeKeepsColor(kSoftEdgePx, true);
    std::cout << "[4] mover sem deformar é exato...\n";
    TestPlainMoveIsExact();
    std::cout << "[5] a prévia mostra a cor que vai ficar...\n";
    TestPreviewMatchesResult();
    std::cout << "[PASS] TransformEdge\n";
    return 0;
}
