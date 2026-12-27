#include "../src/brush/brush_default_presets.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/core/linework/linework_rasterizer.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_key_handler.hpp"
#include "../src/ui/canvas/canvas_liquify_handler.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QScreen>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace Draw;

namespace {

constexpr int kCanvasPx = 700;      // 3×3 ladrilhos: o traço cruza emendas
constexpr int kWidgetW = 480;
constexpr int kWidgetH = 360;
constexpr int kStrokeSteps = 8;

void SendMouse(QWidget& target, QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
    QMouseEvent ev(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&target, &ev);
}

BrushParams PresetParams(const std::string& id) {
    std::vector<BrushPreset> presets;
    AppendDefaultBrushPresets(presets);
    for (const BrushPreset& preset : presets) {
        if (preset.id == id) {
            return preset.params;
        }
    }
    assert(false && "preset padrão não encontrado");
    return BrushParams{};
}

// Degradê suave na camada de baixo; a de cima fica vazia e ativa (é onde o traço pinta).
// `translucent`: o degradê fica semitransparente (o papel aparece por baixo).
std::shared_ptr<Canvas> MakeDocument(bool translucent = false) {
    constexpr int kRedBase = 40;
    constexpr int kRedSlope = 6;
    constexpr int kGreenBase = 60;
    constexpr int kGreenSlope = 7;
    constexpr uint8_t kBlue = 170;
    constexpr int kAlphaBase = 90;
    constexpr int kAlphaSlope = 12;
    auto canvas = std::make_shared<Canvas>(kCanvasPx, kCanvasPx, 300.0);
    canvas->AddLayer("Top", LayerType::Raster);
    Layer* base = canvas->GetLayer(0);
    for (int y = 0; y < kCanvasPx; ++y) {
        for (int x = 0; x < kCanvasPx; ++x) {
            const int alpha = translucent ? kAlphaBase + (x + y) / kAlphaSlope : 255;
            base->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(kRedBase + x / kRedSlope),
                                                static_cast<uint8_t>(kGreenBase + y / kGreenSlope),
                                                kBlue, static_cast<uint8_t>(alpha)));
        }
    }
    base->BumpRevision();
    canvas->SetActiveLayerIndex(1);
    return canvas;
}

// Um CanvasWidget como janela, pronto para receber um traço.
struct StrokeView {
    BrushEngine engine;
    Renderer renderer{2};
    CanvasWidget widget;

    StrokeView(const std::shared_ptr<Canvas>& canvas, const BrushParams& params, float zoom, float rotation_deg)
        : widget(canvas, engine, renderer) {
        widget.resize(kWidgetW, kWidgetH);
        widget.show();
        QApplication::processEvents();
        widget.SetActiveTool(ToolId::Pen);
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(20, 240, 30, 255));
        widget.SetZoom(zoom);
        widget.SetRotationDegrees(rotation_deg);
        widget.RecompositeAll();
        QApplication::processEvents();
    }
};

// O que o Qt guardou da janela depois das repinturas parciais do traço.
QImage ScreenContents(CanvasWidget& widget) {
    return widget.screen()->grabWindow(widget.winId()).toImage().convertToFormat(QImage::Format_RGB32);
}

// O widget pintado inteiro, do zero.
QImage FullRepaint(CanvasWidget& widget) {
    return widget.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

QPointF StrokePoint01(double t) {
    constexpr double kWave = 18.0;
    constexpr double kWaveTurns = 7.0;
    const QPointF from(kWidgetW * 0.3, kWidgetH * 0.3);
    const QPointF to(kWidgetW * 0.7, kWidgetH * 0.7);
    return from + (to - from) * t + QPointF(0.0, kWave * std::sin(t * kWaveTurns));
}

// Teste 1: a cada evento do traço, a tela (repinturas parciais) é igual ao widget repintado inteiro.
// Sem rotação: com a vista girada o Qt não pinta um recorte igual ao todo nem antes desta mudança.
void TestScreenMatchesFullRepaintDuringStroke() {
    const float zooms[] = {0.5f, 1.0f, 2.0f, 4.0f, 8.0f};
    const char* brushes[] = {"builtin_pen", "builtin_airbrush", "builtin_smudge"};
    constexpr double kLargeBrushPx = 40.0;
    for (const char* brush_id : brushes) {
        BrushParams params = PresetParams(brush_id);
        if (std::string(brush_id) != "builtin_pen") {
            params.size = kLargeBrushPx;
        }
        for (float zoom : zooms) {
            StrokeView view(MakeDocument(), params, zoom, 0.0f);
            const QImage before = ScreenContents(view.widget);
            SendMouse(view.widget, QEvent::MouseButtonPress, StrokePoint01(0.0), Qt::LeftButton);
            QApplication::processEvents();
            for (int i = 1; i <= kStrokeSteps; ++i) {
                SendMouse(view.widget, QEvent::MouseMove, StrokePoint01(static_cast<double>(i) / kStrokeSteps),
                          Qt::LeftButton);
                QApplication::processEvents();
                assert(ScreenContents(view.widget) == FullRepaint(view.widget));
            }
            assert(ScreenContents(view.widget) != before);
            SendMouse(view.widget, QEvent::MouseButtonRelease, StrokePoint01(1.0), Qt::NoButton);
            QApplication::processEvents();
            (void)before;
        }
    }
    std::cout << "Teste 1: tela igual à repintura completa a cada evento, em 5 zooms e 3 pincéis. OK" << std::endl;
}

// Guarda o retângulo de cada paintEvent do widget.
class PaintRecorder : public QObject {
public:
    std::vector<QRect> rects;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Paint) {
            rects.push_back(static_cast<QPaintEvent*>(event)->rect());
        }
        return QObject::eventFilter(watched, event);
    }
};

// Teste 2: com zoom alto, cada evento do traço repinta só a vizinhança do carimbo, não o ladrilho
// inteiro (que a 400% ocupa 1024 px de tela, mais que o widget).
void TestStepRepaintsOnlyAroundTheDab() {
    constexpr float kZoom = 4.0f;
    constexpr int kMaxStepPaintPx = 200;   // carimbo de 10 px + deslocamento + cursor, a 400%
    StrokeView view(MakeDocument(), PresetParams("builtin_pen"), kZoom, 0.0f);
    PaintRecorder recorder;
    view.widget.installEventFilter(&recorder);
    SendMouse(view.widget, QEvent::MouseButtonPress, StrokePoint01(0.0), Qt::LeftButton);
    QApplication::processEvents();
    recorder.rects.clear();
    for (int i = 1; i <= kStrokeSteps; ++i) {
        SendMouse(view.widget, QEvent::MouseMove, StrokePoint01(static_cast<double>(i) / kStrokeSteps),
                  Qt::LeftButton);
        QApplication::processEvents();
    }
    assert(recorder.rects.size() == static_cast<size_t>(kStrokeSteps));
    for (const QRect& rect : recorder.rects) {
        assert(rect.width() <= kMaxStepPaintPx);
        assert(rect.height() <= kMaxStepPaintPx);
        (void)rect;
    }
    SendMouse(view.widget, QEvent::MouseButtonRelease, StrokePoint01(1.0), Qt::NoButton);
    QApplication::processEvents();
    view.widget.removeEventFilter(&recorder);
    std::cout << "Teste 2: a 400%, cada evento repinta só a vizinhança do carimbo. OK" << std::endl;
}

// Teste 3: o retângulo de tela de um trecho do canvas alcança um pixel de canvas além dele para
// cada lado (o filtro suave espalha o pixel alterado no vizinho), também com zoom alto e vista girada.
void TestScreenRectReachesFilterNeighbours() {
    constexpr float kZoom = 8.0f;
    constexpr float kRotationDeg = 20.0f;
    const RectI canvas_rect(300, 300, 310, 310);
    StrokeView view(MakeDocument(), PresetParams("builtin_pen"), kZoom, kRotationDeg);
    const QRect screen_rect = view.widget.MapCanvasRectToScreen(canvas_rect);
    const Vec2 center(view.widget.width() * 0.5, view.widget.height() * 0.5);
    const Vec2 neighbours[] = {
        Vec2(canvas_rect.x0 - 1, canvas_rect.y0 - 1), Vec2(canvas_rect.x1 + 1, canvas_rect.y0 - 1),
        Vec2(canvas_rect.x0 - 1, canvas_rect.y1 + 1), Vec2(canvas_rect.x1 + 1, canvas_rect.y1 + 1)};
    for (const Vec2& neighbour : neighbours) {
        const Vec2 on_screen = view.widget.CanvasToScreen(neighbour, center);
        assert(QRectF(screen_rect).contains(QPointF(on_screen.x, on_screen.y)));
        (void)on_screen;
    }
    (void)screen_rect;
    std::cout << "Teste 3: o retângulo de tela cobre o alcance do filtro suave. OK" << std::endl;
}

// O pixel de tela (x, y) cai dentro da folha, a mais de `margin` pixels de canvas da borda?
bool InsideSheet(const CanvasWidget& widget, int x, int y, double margin) {
    constexpr double kPixelCenter = 0.5;
    const Vec2 canvas_pos = widget.MapScreenToCanvas(QPointF(x + kPixelCenter, y + kPixelCenter));
    return canvas_pos.x >= margin && canvas_pos.y >= margin &&
           canvas_pos.x <= kCanvasPx - margin && canvas_pos.y <= kCanvasPx - margin;
}

// Pixels com a cor exata do papel dentro da folha. A camada de baixo é opaca e nunca branca, então
// cada um é um pixel que nenhum ladrilho cobriu.
int CountPaperDots(const CanvasWidget& widget, const QImage& image) {
    constexpr double kSheetMargin = 2.0;
    const QRgb paper = qRgb(255, 255, 255);
    int dots = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) == paper && InsideSheet(widget, x, y, kSheetMargin)) {
                ++dots;
            }
        }
    }
    return dots;
}

struct RotatedView {
    float zoom;
    float rotation_deg;
};

// Teste 4: com a vista girada não sobra pixel da cor do papel na emenda entre ladrilhos, nem na
// repintura completa nem na tela durante o traço. (Sem a costura, estas vistas têm pontos.)
void TestRotatedViewHasNoPaperDots() {
    const RotatedView views[] = {{0.8f, 33.0f}, {1.0f, 7.0f}, {1.0f, 33.0f}, {1.5f, 20.0f},
                                 {2.0f, -20.0f}, {2.0f, 20.0f}, {2.9f, 20.0f}};
    for (const RotatedView& view_setup : views) {
        StrokeView view(MakeDocument(), PresetParams("builtin_pen"), view_setup.zoom, view_setup.rotation_deg);
        assert(CountPaperDots(view.widget, FullRepaint(view.widget)) == 0);
        SendMouse(view.widget, QEvent::MouseButtonPress, StrokePoint01(0.0), Qt::LeftButton);
        QApplication::processEvents();
        constexpr int kLongStrokeSteps = 24;
        for (int i = 1; i <= kLongStrokeSteps; ++i) {
            SendMouse(view.widget, QEvent::MouseMove, StrokePoint01(static_cast<double>(i) / kLongStrokeSteps),
                      Qt::LeftButton);
            QApplication::processEvents();
        }
        assert(CountPaperDots(view.widget, ScreenContents(view.widget)) == 0);
        SendMouse(view.widget, QEvent::MouseButtonRelease, StrokePoint01(1.0), Qt::NoButton);
        QApplication::processEvents();
        assert(CountPaperDots(view.widget, ScreenContents(view.widget)) == 0);
    }
    std::cout << "Teste 4: vista girada sem pontos da cor do papel nas emendas. OK" << std::endl;
}

// A mesma vista desenhada a partir de UMA imagem do canvas inteiro já sobre o papel: sem emendas.
QImage SeamlessReference(const CanvasWidget& widget, const Canvas& canvas) {
    const ViewState& view = widget.GetViewState();
    QImage whole(kCanvasPx, kCanvasPx, QImage::Format_ARGB32_Premultiplied);
    whole.fill(CanvasOverlayRenderer::WorkspaceColor());
    {
        constexpr int kLastTile = (kCanvasPx - 1) / Tile::SIZE;
        QPainter painter(&whole);
        CanvasOverlayRenderer::DrawPaper(painter, canvas);
        CanvasOverlayRenderer::DrawTiledCanvas(painter, widget.TileCache(), 0, kLastTile, 0, kLastTile, false);
    }
    QImage reference(kWidgetW, kWidgetH, QImage::Format_RGB32);
    QPainter painter(&reference);
    painter.fillRect(reference.rect(), CanvasOverlayRenderer::WorkspaceColor());
    painter.translate(kWidgetW * 0.5 + view.pan.x, kWidgetH * 0.5 + view.pan.y);
    painter.rotate(RadToDeg(view.rotation_rad));
    painter.scale(view.zoom, view.zoom);
    painter.translate(-kCanvasPx * 0.5, -kCanvasPx * 0.5);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, CanvasOverlayRenderer::NeedsSmoothFilter(view));
    painter.drawImage(0, 0, whole);
    return reference;
}

int MaxChannelDifference(QRgb a, QRgb b) {
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
}

// Teste 5: a costura não muda a cor de conteúdo semitransparente (nada é mesclado duas vezes), com
// papel branco e com papel transparente (xadrez): a vista girada bate com a referência sem emendas.
void TestSeamsKeepTranslucentColours() {
    constexpr int kMaxDifference = 8;      // arredondamento do filtro suave; uma emenda errada passa de 80
    constexpr double kSheetMargin = 4.0;   // fora do contorno da folha
    // Zoom fracionário SEM giro (ex.: "caber na janela" ao abrir o programa) também filtra cada
    // ladrilho separado: sem a costura a borda puxa o papel e aparecem linhas claras nas emendas.
    const RotatedView views[] = {{0.5f, 20.0f}, {1.0f, 45.0f}, {1.5f, 20.0f}, {2.9f, 33.0f},
                                 {0.45f, 0.0f}, {0.8f, 0.0f}, {1.5f, 0.0f}};
    for (const bool transparent_paper : {false, true}) {
        for (const RotatedView& view_setup : views) {
            const std::shared_ptr<Canvas> canvas = MakeDocument(true);
            if (transparent_paper) {
                canvas->SetPaperColor(Color32(255, 255, 255, 0));
            }
            StrokeView view(canvas, PresetParams("builtin_pen"), view_setup.zoom, view_setup.rotation_deg);
            view.widget.SetActiveTool(ToolId::Hand);   // sem o círculo do pincel por cima
            QApplication::processEvents();
            const QImage shown = FullRepaint(view.widget);
            const QImage reference = SeamlessReference(view.widget, *canvas);
            for (int y = 0; y < shown.height(); ++y) {
                for (int x = 0; x < shown.width(); ++x) {
                    if (!InsideSheet(view.widget, x, y, kSheetMargin)) {
                        continue;
                    }
                    assert(MaxChannelDifference(shown.pixel(x, y), reference.pixel(x, y)) <= kMaxDifference);
                }
            }
        }
    }
    std::cout << "Teste 5: conteúdo semitransparente girado igual à referência sem emendas. OK" << std::endl;
}

// Teste 6: zoom 100% sem giro com a vista a meio pixel (janela de largura/altura ímpar, ou pan
// fracionário) e a folha maior que a janela. O Qt arredondava a posição de cada ladrilho sozinho
// (meio pixel negativo para um lado, positivo para o outro) e sobrava uma linha de papel na emenda.
void TestHalfPixelViewHasNoSeams() {
    constexpr double kHalfPixel = 0.5;
    const Vec2 pans[] = {Vec2(kHalfPixel, 0.0), Vec2(0.0, kHalfPixel), Vec2(kHalfPixel, kHalfPixel),
                         Vec2(-kHalfPixel, -kHalfPixel)};
    for (const Vec2& pan : pans) {
        StrokeView view(MakeDocument(), PresetParams("builtin_pen"), 1.0f, 0.0f);
        view.widget.SetActiveTool(ToolId::Hand);   // sem o círculo do pincel por cima
        view.widget.SetViewportPan(pan);
        view.widget.update();
        QApplication::processEvents();
        assert(CountPaperDots(view.widget, FullRepaint(view.widget)) == 0);

        view.widget.SetActiveTool(ToolId::Pen);
        SendMouse(view.widget, QEvent::MouseButtonPress, StrokePoint01(0.0), Qt::LeftButton);
        QApplication::processEvents();
        for (int i = 1; i <= kStrokeSteps; ++i) {
            SendMouse(view.widget, QEvent::MouseMove, StrokePoint01(static_cast<double>(i) / kStrokeSteps),
                      Qt::LeftButton);
            QApplication::processEvents();
        }
        assert(CountPaperDots(view.widget, ScreenContents(view.widget)) == 0);
        SendMouse(view.widget, QEvent::MouseButtonRelease, StrokePoint01(1.0), Qt::NoButton);
        QApplication::processEvents();
        assert(CountPaperDots(view.widget, ScreenContents(view.widget)) == 0);
    }
    std::cout << "Teste 6: zoom 100% a meio pixel sem linhas de papel nas emendas. OK" << std::endl;
}

// A tela de agora (repinturas parciais, só os ladrilhos à vista) = o documento recomposto do zero.
void AssertScreenIsFresh(CanvasWidget& widget) {
    QApplication::processEvents();
    const QImage shown = ScreenContents(widget);
    assert(shown == FullRepaint(widget));
    widget.RecompositeAll();
    assert(shown == FullRepaint(widget));
}

// Teste 7: Liquify, nó do Linework e setas do Mover recompõem na repintura e só o que está à vista.
// A tela tem de acompanhar o gesto, também com vários eventos por quadro, e o que ficou fora da
// vista tem de aparecer certo ao afastar o zoom.
void TestGesturesKeepScreenFresh() {
    for (const float zoom : {0.5f, 1.0f, 4.0f}) {
        {
            const std::shared_ptr<Canvas> canvas = MakeDocument(true);
            canvas->SetActiveLayerIndex(0);
            BrushParams params = PresetParams("builtin_pen");
            params.size = 90;
            StrokeView view(canvas, params, zoom, 0.0f);
            view.widget.SetActiveTool(ToolId::Liquify);
            const QImage before = ScreenContents(view.widget);
            SendMouse(view.widget, QEvent::MouseButtonPress, StrokePoint01(0.0), Qt::LeftButton);
            for (int i = 1; i <= kStrokeSteps; ++i) {
                SendMouse(view.widget, QEvent::MouseMove, StrokePoint01(double(i) / kStrokeSteps), Qt::LeftButton);
                if (i % 3 != 0) {   // às vezes dois eventos no mesmo quadro
                    AssertScreenIsFresh(view.widget);
                }
            }
            SendMouse(view.widget, QEvent::MouseButtonRelease, StrokePoint01(1.0), Qt::NoButton);
            AssertScreenIsFresh(view.widget);
            assert(ScreenContents(view.widget) != before);
            CanvasLiquifyHandler::Cancel(view.widget);
            AssertScreenIsFresh(view.widget);
            view.widget.SetZoom(0.4f);
            AssertScreenIsFresh(view.widget);
        }
        {
            const std::shared_ptr<Canvas> canvas = MakeDocument();
            Layer* lines = canvas->AddLayer("Linhas", LayerType::VectorLinework).get();
            LineworkStroke stroke;
            for (const Vec2& at : {Vec2(60, 80), Vec2(350, 350), Vec2(640, 600)}) {
                ControlNode node;
                node.position = at;
                node.weight = 30;
                node.color = Color32(200, 30, 40, 200);
                stroke.nodes.push_back(node);
            }
            const LineworkStrokeId id = lines->Linework()->AddStroke(std::move(stroke));
            RasterizeAllLinework(*lines->Linework(), lines->Grid());
            canvas->SetActiveLayerIndex(2);
            StrokeView view(canvas, PresetParams("builtin_pen"), zoom, 0.0f);
            view.widget.SetActiveTool(ToolId::LineworkEdit);
            const QPointF middle(kWidgetW * 0.5, kWidgetH * 0.5);   // o nó do meio, no centro da folha
            const QImage before = ScreenContents(view.widget);
            SendMouse(view.widget, QEvent::MouseButtonPress, middle, Qt::LeftButton);
            for (int i = 1; i <= kStrokeSteps; ++i) {
                SendMouse(view.widget, QEvent::MouseMove, middle + QPointF(i * 9, i * -5), Qt::LeftButton);
                if (i % 3 == 0) {
                    AssertScreenIsFresh(view.widget);
                }
            }
            const QPointF end = middle + QPointF(kStrokeSteps * 9, kStrokeSteps * -5);
            SendMouse(view.widget, QEvent::MouseButtonRelease, end, Qt::NoButton);   // o último move ainda não saiu
            const Vec2 expected = view.widget.MapScreenToCanvas(end);
            const Vec2 node = lines->Linework()->FindStroke(id)->nodes[1].position;
            assert((node - expected).Length() < 1e-6);
            SparseGrid fresh;
            RasterizeAllLinework(*lines->Linework(), fresh);
            assert(fresh.ActiveTileCount() == lines->Grid().ActiveTileCount());
            for (const auto& [key, tile] : fresh.Tiles()) {
                const Tile* other = std::as_const(lines->Grid()).GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
                assert(other && std::memcmp(tile->Data(), other->Data(), Tile::BYTE_SIZE) == 0);
            }
            AssertScreenIsFresh(view.widget);
            assert(ScreenContents(view.widget) != before);
            view.widget.SetZoom(0.4f);
            AssertScreenIsFresh(view.widget);
        }
        {
            const std::shared_ptr<Canvas> canvas = MakeDocument();
            canvas->SetActiveLayerIndex(0);
            StrokeView view(canvas, PresetParams("builtin_pen"), zoom, 0.0f);
            view.widget.SetActiveTool(ToolId::Move);
            const QImage before = ScreenContents(view.widget);
            for (int i = 0; i < kStrokeSteps; ++i) {
                CanvasKeyHandler::Nudge(view.widget, 5, -3);
            }
            AssertScreenIsFresh(view.widget);
            assert(ScreenContents(view.widget) != before);
            view.widget.Undo();
            AssertScreenIsFresh(view.widget);
            view.widget.SetZoom(0.4f);
            AssertScreenIsFresh(view.widget);
        }
    }
    std::cout << "Teste 7: liquify, nó do Linework e setas mantêm a tela em dia. OK" << std::endl;
}

// Tela a 200% com zoom de 50%: a escala total é 1, e a pintura jogava o zoom fora: a folha saía no
// dobro do tamanho.
void TestHalfZoomOnDoubleScaleScreen() {
    constexpr int kViewPx = 200;
    constexpr int kSheetPx = 200;   // a 50% ocupa 100 px no meio da vista
    constexpr double kScreenScale = 2.0;
    Canvas canvas(kSheetPx, kSheetPx, 300.0);
    QImage tile(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
    tile.fill(QColor(200, 30, 30));
    const std::unordered_map<uint64_t, QImage> tiles{{MakeTileKey(0, 0), tile}};
    ViewState view;
    view.zoom = 0.5f;
    // Como a tela do traço: o widget pintado com a escala por fora da transformação da vista.
    QImage screen(QSize(kViewPx, kViewPx) * kScreenScale, QImage::Format_ARGB32_Premultiplied);
    screen.setDevicePixelRatio(kScreenScale);
    QPainter painter(&screen);
    CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(kViewPx, kViewPx),
                                              QRect(0, 0, kViewPx, kViewPx));
    painter.end();
    const auto at = [&screen](int px) { return screen.pixelColor(QPoint(px, px) * kScreenScale); };
    assert(at(kViewPx / 2) == QColor(200, 30, 30));
    assert(at(kViewPx / 8) == CanvasOverlayRenderer::WorkspaceColor());
    assert(at(kViewPx * 7 / 8) == CanvasOverlayRenderer::WorkspaceColor());   // sem o zoom, a folha chega aqui
    std::cout << "Tela a 200% com zoom de 50%: a folha fica do tamanho certo. OK" << std::endl;
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestScreenMatchesFullRepaintDuringStroke();
    TestStepRepaintsOnlyAroundTheDab();
    TestScreenRectReachesFilterNeighbours();
    TestRotatedViewHasNoPaperDots();
    TestSeamsKeepTranslucentColours();
    TestHalfPixelViewHasNoSeams();
    TestGesturesKeepScreenFresh();
    TestHalfZoomOnDoubleScaleScreen();
    std::cout << "StrokeRepaint: todos os testes passaram." << std::endl;
    return 0;
}
