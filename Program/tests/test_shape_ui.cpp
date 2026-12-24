// F54 — ferramenta Formas na StartMain real, por eventos de mouse: o contorno tem os mesmos pixels de
// alimentar o motor com os mesmos pontos (I8), cada forma é UM passo de desfazer, o preenchimento usa a
// cor certa e vai por baixo do contorno, a proporção presa faz quadrado e círculo, Esc e trocar de
// ferramenta largam o arraste, o pincel é o último usado (borracha não conta), e simetria, máscara,
// seleção e sala do Draw Coop são respeitadas.
#include "../src/brush/brush_manager.hpp"
#include "../src/tools/shape_tool.hpp"
#include "../src/ui/canvas/canvas_symmetry_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/main_window/startmain.h"
#include "../src/ui/tool_panels/tool_panel_widget.hpp"
#include "canvas_pixel_hash.hpp"
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QStandardPaths>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <utility>
#include <vector>

using namespace Draw;

namespace {

constexpr int kWindowWidth = 900;
constexpr int kWindowHeight = 700;
constexpr double kPenSizePx = 6;
constexpr Color32 kInk{200, 30, 40, 255};
constexpr Color32 kSecond{20, 160, 60, 255};

constexpr ShapeKind kAllKinds[] = {ShapeKind::Line,    ShapeKind::Rectangle, ShapeKind::Ellipse, ShapeKind::RoundedRectangle,
                                   ShapeKind::Triangle, ShapeKind::Diamond,  ShapeKind::Polygon, ShapeKind::Star,
                                   ShapeKind::Arrow,    ShapeKind::Heart};

bool Same(Vec2 a, Vec2 b) { return a.x == b.x && a.y == b.y; }

void TestGeometry() {
    std::cout << "[1] pontas e caminhos" << std::endl;
    ShapeSettings s;
    s.kind = ShapeKind::Rectangle;
    ShapeEnds e = ShapeEndsFromDrag(s, {10, 10}, {40, 0}, true);
    assert((Same(e.a, {10, 10}) && Same(e.b, {40, -20})));   // quadrado, para o lado do arraste
    s.from_center = true;
    e = ShapeEndsFromDrag(s, {10, 10}, {40, 20}, false);
    assert((Same(e.a, {-20, 0}) && Same(e.b, {40, 20})));
    s = {ShapeKind::Line, ShapePaint::Fill, false};
    assert(s.Strokes() && !s.Fills());   // linha não tem dentro
    e = ShapeEndsFromDrag(s, {0, 0}, {100, 4}, true);
    assert(std::abs(e.b.y) < 1e-9 && e.b.x > 99);

    for (ShapeKind kind : kAllKinds) {
        const std::vector<Vec2> path = ShapePath(kind, {{10, 20}, {110, 80}});
        const bool closed = kind != ShapeKind::Line;
        assert(closed == Same(path.front(), path.back()));
        for (size_t i = 1; i < path.size(); ++i) {
            assert((path[i] - path[i - 1]).Length() <= 3.0);
        }
        for (const Vec2 p : path) {
            if (kind == ShapeKind::Arrow) {
                break;   // vai de ponta a ponta: não cabe na caixa
            }
            assert(p.x > 9.99 && p.x < 110.01 && p.y > 19.99 && p.y < 80.01);
            const double u = (p.x - 60) / 50;
            const double v = (p.y - 50) / 30;
            assert(kind != ShapeKind::Ellipse || std::abs(u * u + v * v - 1) < 1e-9);
        }
    }
    // As que ocupam a caixa inteira encostam nos quatro lados.
    for (ShapeKind kind : {ShapeKind::RoundedRectangle, ShapeKind::Triangle, ShapeKind::Diamond, ShapeKind::Heart}) {
        Vec2 lo(1e9, 1e9);
        Vec2 hi(-1e9, -1e9);
        for (const Vec2 p : ShapePath(kind, {{10, 20}, {110, 80}})) {
            lo = Vec2(std::min(lo.x, p.x), std::min(lo.y, p.y));
            hi = Vec2(std::max(hi.x, p.x), std::max(hi.y, p.y));
        }
        assert(lo.x < 10.1 && lo.y < 20.1 && hi.x > 109.9 && hi.y > 79.9);
    }
    // Polígono: `points` vértices no círculo; estrela: o mesmo número de pontas, com os vãos para dentro.
    for (const int count : {3, 6, 9}) {
        for (const ShapeKind kind : {ShapeKind::Polygon, ShapeKind::Star}) {
            int tips = 0;
            for (const Vec2 p : ShapePath(kind, {{0, 0}, {100, 100}}, count)) {
                tips += std::abs((p - Vec2(50, 50)).Length() - 50) < 1e-9 ? 1 : 0;
            }
            assert(tips == count + 1);   // a primeira ponta fecha a forma
        }
    }
    assert(Same(ShapePath(ShapeKind::Triangle, {{0, 100}, {100, 0}}).front(), {50, 100}));   // para cima: de cabeça para baixo
    s = {ShapeKind::Arrow, ShapePaint::Both, false};
    assert(s.Fills() && s.Strokes());
    e = ShapeEndsFromDrag(s, {0, 0}, {100, 4}, true);
    assert(std::abs(e.b.y) < 1e-9);
    const std::vector<Vec2> flat = ShapePath(ShapeKind::Ellipse, {{0, 5}, {50, 5}});   // sem altura
    assert(flat.size() > 2 && std::isfinite(flat[1].x) && std::isfinite(flat[1].y));
}

struct Window {
    StartMain main;
    CanvasWidget& canvas;
    ToolPanelWidget& panel;
    QPoint center;
    Layer* layer;

    Window() : canvas(*Init(main).GetCanvasWidget()), panel(*main.GetToolPanelWidget()) {
        canvas.ZoomReset();
        QApplication::processEvents();
        center = canvas.rect().center();
        layer = canvas.GetCanvas()->ActiveLayer();
        canvas.SetSecondaryColor(kSecond);
        main.GetBrushEngine().SetActiveColor(kInk);
        panel.SelectTool(ToolId::Shape);
        BrushParams pen = panel.CurrentParams();
        pen.size = kPenSizePx;
        pen.min_size_ratio = 1.0;
        panel.SetBrushParams(pen);
        main.GetBrushEngine().SetParams(pen);
    }
    ~Window() {
        panel.SelectTool(ToolId::Pen);
        main.SettingsStore().ResetToDefaults();
    }
    static StartMain& Init(StartMain& window) {
        window.SettingsStore().ResetToDefaults();
        window.resize(kWindowWidth, kWindowHeight);
        window.show();
        window.activateWindow();
        QApplication::processEvents();
        window.GetToolPanelWidget()->SelectTool(ToolId::Pen);
        QApplication::processEvents();
        return window;
    }

    void Mouse(QEvent::Type type, QPoint at, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, QPointF(at), QPointF(at), Qt::LeftButton, held, mods);
        QApplication::sendEvent(&canvas, &ev);
    }
    void Drag(QPoint from, QPoint to, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        Mouse(QEvent::MouseButtonPress, center + from);
        Mouse(QEvent::MouseMove, center + to, mods);
        Mouse(QEvent::MouseButtonRelease, center + to, mods);
    }
    void Choose(ShapeKind kind, ShapePaint paint) {
        const auto& options = panel.ShapeOptions();
        options.kind->setCurrentIndex(options.kind->findData(static_cast<int>(kind)));
        options.paint->setCurrentIndex(options.paint->findData(static_cast<int>(paint)));
    }
    [[nodiscard]] Vec2 At(QPoint offset) const { return canvas.MapScreenToCanvas(center + offset); }
    [[nodiscard]] Color32 Pixel(QPoint offset) const {
        const Vec2 p = At(offset);
        return layer->Grid().GetPixel(static_cast<int>(p.x), static_cast<int>(p.y));
    }
    [[nodiscard]] size_t Steps() { return canvas.History().UndoSteps(); }
    [[nodiscard]] uint64_t Hash() { return TestHash::HashCanvasPixels(*canvas.GetCanvas()); }
};

const QPoint kFrom(-80, -50);
const QPoint kTo(70, 60);
const QPoint kInside(0, 0);
const QPoint kOnLeft(-80, 0);   // no lado esquerdo do retângulo

void TestOutlineIsAStroke() {
    std::cout << "[2] contorno = traço do motor com os mesmos pontos; um passo de desfazer" << std::endl;
    for (ShapeKind kind : kAllKinds) {
        Window w;
        w.Choose(kind, ShapePaint::Outline);
        assert(w.panel.ShapeOptions().points_row->isHidden() == !ShapeUsesPoints(kind));
        const uint64_t blank = w.Hash();
        const size_t steps = w.Steps();
        w.Drag(kFrom, kTo);
        const uint64_t drawn = w.Hash();
        assert(drawn != blank && w.Steps() == steps + 1);

        w.canvas.Undo();
        assert(w.Hash() == blank);
        BrushEngine engine;
        engine.SetParams(w.main.GetBrushEngine().Params());
        engine.SetActiveColor(kInk);
        engine.SetStabilizerLevel(0);
        const std::vector<Vec2> path = ShapePath(kind, {w.At(kFrom), w.At(kTo)});
        Canvas& doc = *w.canvas.GetCanvas();
        engine.BeginStroke(doc, StrokePoint(path.front(), 1.0, 0.0, 0.0));
        for (size_t i = 1; i < path.size(); ++i) {
            engine.UpdateStroke(doc, StrokePoint(path[i], 1.0, 0.0, 0.0));
        }
        engine.EndStroke(doc);
        assert(w.Hash() == drawn);
    }
}

void TestSquareCorners() {
    std::cout << "[2b] retângulo sem ressalto nos cantos: nada além de meia espessura" << std::endl;
    Window w;
    w.Choose(ShapeKind::Rectangle, ShapePaint::Outline);
    w.Drag(kFrom, kTo);
    const Vec2 a = w.At(kFrom);
    const Vec2 b = w.At(kTo);
    // Primeiro pixel inteiro fora do contorno, de cada lado.
    const auto before = [](double edge) { return static_cast<int>(std::floor(edge - kPenSizePx / 2)) - 1; };
    const auto after = [](double edge) { return static_cast<int>(std::ceil(edge + kPenSizePx / 2)); };
    // Com a borda bem na divisa do pixel (depende do tamanho da janela), o resto de curva, ~0,01 px, deixa 1.
    constexpr int kInvisibleAlpha = 2;
    const Canvas& doc = *w.canvas.GetCanvas();
    for (int y = 0; y < doc.Height(); ++y) {
        for (const int x : {before(a.x), after(b.x)}) {
            assert(w.layer->Grid().GetPixel(x, y).a <= kInvisibleAlpha);
        }
    }
    for (int x = 0; x < doc.Width(); ++x) {
        for (const int y : {before(a.y), after(b.y)}) {
            assert(w.layer->Grid().GetPixel(x, y).a <= kInvisibleAlpha);
        }
    }
}

void TestFill() {
    std::cout << "[3] preenchimento: por baixo do contorno, na cor certa, num passo só" << std::endl;
    Window w;
    w.Choose(ShapeKind::Rectangle, ShapePaint::Both);
    const uint64_t blank = w.Hash();
    const size_t steps = w.Steps();
    w.Drag(kFrom, kTo);
    const uint64_t both = w.Hash();
    assert(w.Pixel(kInside) == kSecond && w.Pixel(kOnLeft) == kInk && w.Steps() == steps + 1);
    w.canvas.Undo();
    assert(w.Hash() == blank);
    w.canvas.Redo();
    assert(w.Hash() == both);
    w.canvas.Undo();

    w.Choose(ShapeKind::Ellipse, ShapePaint::Fill);
    w.Drag(kFrom, kTo);
    assert(w.Pixel(kInside) == kInk && w.Pixel(kFrom + QPoint(3, 3)).a == 0 && w.Steps() == steps + 1);
    w.canvas.Undo();
    assert(w.Hash() == blank);
}

void TestGesture() {
    std::cout << "[4] proporção, clique, Esc, trocar de ferramenta e soltar perdido" << std::endl;
    Window w;
    w.Choose(ShapeKind::Rectangle, ShapePaint::Fill);
    const uint64_t blank = w.Hash();
    const size_t steps = w.Steps();
    w.Drag({0, 0}, {60, 20}, Qt::ShiftModifier);
    assert(w.Pixel({50, 50}) == kInk && w.Pixel({50, 70}).a == 0);
    w.canvas.Undo();

    w.Drag({0, 0}, {1, 1});   // clique com a mão tremendo
    w.Mouse(QEvent::MouseButtonPress, w.center + kFrom);
    w.Mouse(QEvent::MouseMove, w.center + kTo);
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&w.canvas, &esc);
    w.Mouse(QEvent::MouseButtonRelease, w.center + kTo);
    assert(w.Hash() == blank && w.Steps() == steps);
    w.Mouse(QEvent::MouseButtonPress, w.center + kFrom);
    w.Mouse(QEvent::MouseMove, w.center + kTo);
    w.panel.SelectTool(ToolId::Hand);
    w.Mouse(QEvent::MouseButtonRelease, w.center + kTo);
    assert(w.Hash() == blank && w.Steps() == steps);

    w.panel.SelectTool(ToolId::Shape);
    w.Mouse(QEvent::MouseButtonPress, w.center + kFrom);
    w.Mouse(QEvent::MouseMove, w.center + kTo);
    QMouseEvent lost(QEvent::MouseMove, QPointF(0, 0), QPointF(0, 0), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&w.canvas, &lost);
    assert(w.Steps() == steps + 1 && w.Pixel(kInside) == kInk && w.Pixel({-90, -60}).a == 0);
}

void TestBrushIsTheLastUsed() {
    std::cout << "[5] o pincel é o último usado; borracha e ferramentas sem pincel não contam" << std::endl;
    Window w;
    w.panel.SelectTool(ToolId::Marker);
    const BrushParams marker = w.panel.CurrentParams();
    w.panel.SelectTool(ToolId::Bucket);
    w.panel.SelectTool(ToolId::Shape);
    assert(w.panel.CurrentParams().mode == marker.mode && w.panel.CurrentParams().size == marker.size);
    assert(w.main.GetBrushEngine().Params().mode == marker.mode);
    BrushParams bigger = w.panel.CurrentParams();
    bigger.size = marker.size + 9;   // mexer aqui vale para o próprio pincel
    w.panel.SetBrushParams(bigger);
    w.panel.SelectTool(ToolId::Marker);
    assert(w.panel.CurrentParams().size == bigger.size);
    w.panel.SetBrushParams(marker);

    w.panel.SelectTool(ToolId::Shape);
    w.panel.ToggleEraser();
    assert(w.panel.CurrentToolId() == ToolId::Eraser);
    w.panel.ToggleEraser();
    assert(w.panel.CurrentToolId() == ToolId::Shape && w.panel.CurrentParams().mode == marker.mode);

    // Preset: a sessão guarda a ferramenta e o pincel dela.
    const BrushPreset* preset = nullptr;
    for (size_t i = 0; i < BrushManager::Instance().PresetCount(); ++i) {
        const BrushPreset* candidate = BrushManager::Instance().GetPreset(i);
        if (candidate->tool_category == ToolCategory::Brush && !candidate->id.empty()) {
            preset = candidate;
            break;
        }
    }
    if (preset) {
        const std::string id = preset->id;
        w.panel.RestoreSelection(ToolId::Brush, id);
        const BrushParams of_preset = w.panel.CurrentParams();
        w.panel.SelectTool(ToolId::Shape);
        assert(w.panel.ActivePresetId() == id && w.panel.CurrentParams().size == of_preset.size);
        w.panel.SelectTool(ToolId::Pen);
        w.panel.RestoreSelection(ToolId::Shape, id);
        assert(w.panel.CurrentToolId() == ToolId::Shape && w.panel.ActivePresetId() == id);
        assert(w.panel.CurrentParams().size == of_preset.size && w.panel.CurrentParams().mode == of_preset.mode);
    }
    std::cout << "    preset conferido: " << (preset ? "sim" : "não havia") << std::endl;
}

void TestSymmetryMaskAndSelection() {
    std::cout << "[6] simetria, máscara e seleção" << std::endl;
    {
        Window w;
        CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::LeftRight, kDefaultRadialCount);
        const double cx = CanvasSymmetryHandler::Settings(w.canvas).center.x;
        w.Choose(ShapeKind::Rectangle, ShapePaint::Both);
        const uint64_t blank = w.Hash();
        const size_t steps = w.Steps();
        w.Drag({-120, -30}, {-60, 30});
        const Vec2 inside = w.At({-90, 0});
        const Vec2 border = w.At({-120, 0});
        const auto mirrored = [&](Vec2 p) {
            return w.layer->Grid().GetPixel(static_cast<int>(2 * cx - p.x), static_cast<int>(p.y));
        };
        assert(mirrored(inside) == kSecond && mirrored(border) == kInk && w.Steps() == steps + 1);
        w.canvas.Undo();
        assert(w.Hash() == blank);
        CanvasSymmetryHandler::SetMode(w.canvas, SymmetryMode::Off, kDefaultRadialCount);
    }
    {
        Window w;
        w.Choose(ShapeKind::Rectangle, ShapePaint::Both);
        w.layer->EnableMask();
        w.layer->SetMaskPaintTarget(true);
        assert(w.layer->PaintsOnMask());
        w.canvas.SetSecondaryColor(Color32(0, 0, 0, 255));
        const size_t steps = w.Steps();
        w.Drag(kFrom, kTo);
        const Vec2 p = w.At(kInside);
        assert(w.layer->MaskGrid().GetPixel(static_cast<int>(p.x), static_cast<int>(p.y)).a == 255);
        assert(w.Pixel(kInside).a == 0 && w.Steps() == steps + 1);
        w.canvas.Undo();
        assert(w.layer->MaskGrid().GetPixel(static_cast<int>(p.x), static_cast<int>(p.y)).a == 0);
    }
    {
        Window w;
        w.Choose(ShapeKind::Rectangle, ShapePaint::Both);
        const Vec2 a = w.At({-200, -200});
        const Vec2 b = w.At({0, 200});
        Canvas& doc = *w.canvas.GetCanvas();
        RectI left_half;
        left_half.x0 = static_cast<int>(a.x);
        left_half.y0 = static_cast<int>(a.y);
        left_half.x1 = static_cast<int>(b.x);
        left_half.y1 = static_cast<int>(b.y);
        doc.GetSelection().SelectRect(left_half);
        w.Drag(kFrom, kTo);
        assert(w.Pixel({-20, 0}) == kSecond && w.Pixel({20, 0}).a == 0 && w.Pixel({70, 0}).a == 0);
    }
}

void TestRoom() {
    std::cout << "[7] sala: contorno vai como traço; com preenchimento, como um gesto de ladrilhos" << std::endl;
    Window w;
    int begins = 0;
    int points = 0;
    int ends = 0;
    std::vector<std::pair<int, bool>> deltas;
    bool allowed = true;
    CanvasWidget::CoopEditHooks hooks;
    hooks.in_session = []() { return true; };
    hooks.allow_stroke = [&](int) { return allowed; };
    hooks.stroke_begin = [&](int, const BrushParams&, Color32, const StrokePoint&) { ++begins; };
    hooks.stroke_point = [&](const StrokePoint&) { ++points; };
    hooks.stroke_end = [&](int, const std::unordered_map<uint64_t, TilePtr>&) { ++ends; };
    hooks.submit_delta = [&](int plane, const std::vector<std::pair<int32_t, int32_t>>&,
                             const std::unordered_map<uint64_t, TilePtr>&, bool join) { deltas.emplace_back(plane, join); };
    w.canvas.SetCoopEditHooks(hooks);
    w.Choose(ShapeKind::Rectangle, ShapePaint::Outline);
    w.Drag(kFrom, kTo);
    const size_t path = ShapePath(ShapeKind::Rectangle, {w.At(kFrom), w.At(kTo)}).size();
    assert(begins == 1 && ends == 1 && static_cast<size_t>(points) == path - 1 && deltas.empty());
    w.Choose(ShapeKind::Rectangle, ShapePaint::Both);
    w.Drag(kFrom, kTo);
    assert(begins == 1 && ends == 1 && deltas.size() == 1 && deltas[0].first == w.layer->Id() && !deltas[0].second);
    allowed = false;
    const uint64_t before = w.Hash();
    w.Drag({-20, -20}, {120, 100});
    assert(w.Hash() == before && begins == 1 && deltas.size() == 1);
    w.canvas.SetCoopEditHooks({});
}

} // namespace

int main(int argc, char** argv) {
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    TestGeometry();
    TestOutlineIsAStroke();
    TestSquareCorners();
    TestFill();
    TestGesture();
    TestBrushIsTheLastUsed();
    TestSymmetryMaskAndSelection();
    TestRoom();
    std::cout << "ShapeUi: todos os testes passaram." << std::endl;
    return 0;
}
