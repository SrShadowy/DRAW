// F23e — gestos do balde: laço (motor) e arrastar/laço no canvas com um único desfazer.
#include "../src/brush/brush_engine.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/render/renderer.hpp"
#include "../src/tools/bucket_tool.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/tool_panels/tool_panel_sections.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QMouseEvent>
#include <QSlider>
#include <QVBoxLayout>
#include <cassert>
#include <iostream>
#include <memory>
#include <sstream>
#include <vector>

using namespace Draw;

namespace {

const Color32 kInk(0, 0, 0, 255);
const Color32 kRed(220, 30, 30, 255);

// Três anéis de linha (2 px) lado a lado: A em x [10, 50), B em [70, 110), C em [140, 180); y [30, 80).
void DrawRings(Layer& layer) {
    for (int x0 : {10, 70, 140}) {
        for (int y = 30; y < 80; ++y) {
            for (int x = x0; x < x0 + 40; ++x) {
                const bool ring = (x < x0 + 2 || x >= x0 + 38 || y < 32 || y >= 78);
                if (ring) {
                    layer.Grid().SetPixel(x, y, kInk);
                }
            }
        }
    }
}

// Laço retangular a partir do fundo (5, 20), envolvendo A e B mas não C.
std::vector<Vec2> LassoAroundAB() {
    return {Vec2(5, 20), Vec2(120, 20), Vec2(120, 95), Vec2(5, 95)};
}

bool IsRed(const Layer& layer, int x, int y) {
    return layer.Grid().GetPixel(x, y) == kRed;
}

void TestLassoEngine() {
    std::cout << "[Teste 1] Laco: pinta as areas fechadas dentro, pula linha e fundo\n";
    Canvas canvas(200, 120, 300.0);
    DrawRings(*canvas.ActiveLayer());
    BucketTool::FillLasso(canvas, LassoAroundAB(), kRed, BucketSettings{});
    const Layer& layer = *canvas.ActiveLayer();
    assert(IsRed(layer, 30, 55) && IsRed(layer, 90, 55));      // miolo de A e B
    assert(!IsRed(layer, 160, 55));                             // C fica fora do laço
    assert(layer.Grid().GetPixel(10, 55) == kInk);              // a linha não muda
    assert(!IsRed(layer, 2, 2) && !IsRed(layer, 60, 55));       // o fundo sai do laço

    // Laço que corta B: B não cabe inteiro, fica de fora.
    Canvas cut(200, 120, 300.0);
    DrawRings(*cut.ActiveLayer());
    BucketTool::FillLasso(cut, {Vec2(5, 20), Vec2(90, 20), Vec2(90, 95), Vec2(5, 95)}, kRed, BucketSettings{});
    assert(IsRed(*cut.ActiveLayer(), 30, 55) && !IsRed(*cut.ActiveLayer(), 80, 55));

    // Origem referência: linha numa camada, cor na ativa (vazia).
    Canvas layered(200, 120, 300.0);
    layered.AddLayer("Linha", LayerType::Raster);
    DrawRings(*layered.ActiveLayer());
    layered.ActiveLayer()->SetReference(true);
    layered.SetActiveLayerIndex(0);
    BucketSettings options;
    options.source = BucketSource::ReferenceLayers;
    BucketTool::FillLasso(layered, LassoAroundAB(), kRed, options);
    const Layer& color = *layered.GetLayer(0);
    assert(IsRed(color, 30, 55) && IsRed(color, 90, 55) && !IsRed(color, 160, 55));
    assert(color.Grid().GetPixel(10, 55) == Color32::Transparent());
}

struct GestureFixture {
    std::shared_ptr<Canvas> canvas = std::make_shared<Canvas>(200, 120, 300.0);
    BrushEngine engine;
    Renderer renderer{1};
    std::unique_ptr<CanvasWidget> widget;

    explicit GestureFixture(BucketGesture gesture) {
        DrawRings(*canvas->ActiveLayer());
        widget = std::make_unique<CanvasWidget>(canvas, engine, renderer);
        widget->resize(600, 400);
        widget->show();
        QApplication::processEvents();
        widget->SetActiveTool(ToolId::Bucket);
        engine.SetActiveColor(kRed);
        BucketSettings options;
        options.gesture = gesture;
        widget->SetBucketOptions(options);
    }

    QPointF Screen(double x, double y) const {
        const Vec2 s = widget->CanvasToScreen(Vec2(x, y), Vec2(widget->width() * 0.5, widget->height() * 0.5));
        return QPointF(s.x, s.y);
    }

    void Send(QEvent::Type type, double x, double y, Qt::MouseButtons buttons) {
        const QPointF p = Screen(x, y);
        QMouseEvent ev(type, p, p, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget.get(), &ev);
    }

    // Caminho com pontos intermediários (como a mão faz).
    void Drag(const std::vector<Vec2>& path) {
        Send(QEvent::MouseButtonPress, path.front().x, path.front().y, Qt::LeftButton);
        for (size_t i = 1; i < path.size(); ++i) {
            for (int k = 1; k <= 8; ++k) {
                const double t = k / 8.0;
                Send(QEvent::MouseMove, path[i - 1].x + (path[i].x - path[i - 1].x) * t,
                     path[i - 1].y + (path[i].y - path[i - 1].y) * t, Qt::LeftButton);
            }
        }
        Send(QEvent::MouseButtonRelease, path.back().x, path.back().y, Qt::NoButton);
        QApplication::processEvents();
    }

    const Layer& Layer0() const { return *canvas->ActiveLayer(); }
};

void TestDragGesture() {
    std::cout << "[Teste 2] Arrastar: cada area tocada, um Ctrl+Z para o gesto todo\n";
    GestureFixture f(BucketGesture::Drag);
    f.Drag({Vec2(30, 55), Vec2(90, 55)});
    assert(IsRed(f.Layer0(), 30, 55) && IsRed(f.Layer0(), 90, 55) && !IsRed(f.Layer0(), 160, 55));
    assert(IsRed(f.Layer0(), 60, 55));   // o fundo entre A e B também foi tocado
    f.widget->Undo();
    assert(!IsRed(f.Layer0(), 30, 55) && !IsRed(f.Layer0(), 90, 55) && !IsRed(f.Layer0(), 60, 55));
    assert(!f.widget->History().CanUndo());
}

void TestLassoGesture() {
    std::cout << "[Teste 3] Laco com o mouse, um Ctrl+Z\n";
    GestureFixture f(BucketGesture::Lasso);
    std::vector<Vec2> path = LassoAroundAB();
    path.push_back(path.front());
    f.Drag(path);
    assert(IsRed(f.Layer0(), 30, 55) && IsRed(f.Layer0(), 90, 55) && !IsRed(f.Layer0(), 160, 55));
    assert(!IsRed(f.Layer0(), 60, 55));
    f.widget->Undo();
    assert(!IsRed(f.Layer0(), 30, 55) && !IsRed(f.Layer0(), 90, 55));
    assert(!f.widget->History().CanUndo());
}

void TestClickUnchanged() {
    std::cout << "[Teste 4] Clique (padrao): arrastar nao preenche outras areas\n";
    GestureFixture f(BucketGesture::Click);
    f.Drag({Vec2(30, 55), Vec2(90, 55)});
    assert(IsRed(f.Layer0(), 30, 55) && !IsRed(f.Layer0(), 90, 55));
}

// Anel de linha (3 px) em x [60, 120), y [30, 90), com uma abertura de 4 px no alto (x [88, 92)).
void DrawOpenRing(Layer& layer) {
    for (int y = 30; y < 90; ++y) {
        for (int x = 60; x < 120; ++x) {
            const bool ring = (x < 63 || x >= 117 || y < 33 || y >= 87);
            const bool gap = (y < 33 && x >= 88 && x < 92);
            if (ring && !gap) {
                layer.Grid().SetPixel(x, y, kInk);
            }
        }
    }
}

void TestLassoClosesOpenShapes() {
    std::cout << "[Teste 5] Laco + Fechar formas abertas: forma com abertura conta como fechada\n";
    const std::vector<Vec2> lasso{Vec2(40, 15), Vec2(140, 15), Vec2(140, 105), Vec2(40, 105)};
    BucketSettings options;
    options.gap_close_px = 8;

    Canvas plain(200, 120, 300.0);
    DrawOpenRing(*plain.ActiveLayer());
    BucketTool::FillLasso(plain, lasso, kRed, options);   // opção desligada: o miolo vaza e fica de fora
    assert(!IsRed(*plain.ActiveLayer(), 90, 60));

    options.lasso_close_gaps = true;
    Canvas closed(200, 120, 300.0);
    DrawOpenRing(*closed.ActiveLayer());
    BucketTool::FillLasso(closed, lasso, kRed, options);
    const Layer& layer = *closed.ActiveLayer();
    assert(IsRed(layer, 90, 60) && IsRed(layer, 64, 34) && IsRed(layer, 116, 86));   // miolo até a linha
    assert(!IsRed(layer, 50, 60) && !IsRed(layer, 90, 20));   // o fundo (sai do laço) não
    assert(layer.Grid().GetPixel(61, 60) == kInk);             // a linha não muda

    // Vão maior que o valor: continua aberta.
    options.gap_close_px = 2;
    Canvas wide(200, 120, 300.0);
    DrawOpenRing(*wide.ActiveLayer());
    BucketTool::FillLasso(wide, lasso, kRed, options);
    assert(!IsRed(*wide.ActiveLayer(), 90, 60));
}

void TestLassoCloseGapsSettingAndPanel() {
    std::cout << "[Teste 6] Fechar formas abertas: gravado, e a caixa so aparece no Laco\n";
    BucketSettings saved;
    saved.gesture = BucketGesture::Lasso;
    saved.lasso_close_gaps = true;
    saved.gap_close_px = 8;
    std::ostringstream out;
    UserSettingsBucketIO::Write(out, saved);
    const std::string bytes = out.str();
    BucketSettings read;
    assert(UserSettingsBucketIO::Read(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), read));
    assert(read == saved);

    QWidget owner;
    auto* layout = new QVBoxLayout(&owner);
    const ToolPanelSections::BucketControls controls =
        ToolPanelSections::BuildBucketOptions(&owner, layout, [] {});
    BucketSettings settings;
    settings.gesture = BucketGesture::Lasso;
    controls.Sync(settings);
    assert(controls.lasso_close_gaps->isVisibleTo(controls.container));
    controls.lasso_close_gaps->setChecked(true);   // com Fechar vãos em 0, sugere um valor
    assert(controls.gap->value() == kDefaultLassoGapPx);
    assert(controls.Read().lasso_close_gaps);
    settings.gesture = BucketGesture::Click;
    controls.Sync(settings);
    assert(!controls.lasso_close_gaps->isVisibleTo(controls.container));
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestLassoEngine();
    TestDragGesture();
    TestLassoGesture();
    TestClickUnchanged();
    TestLassoClosesOpenShapes();
    TestLassoCloseGapsSettingAndPanel();
    std::cout << "OK\n";
    return 0;
}
