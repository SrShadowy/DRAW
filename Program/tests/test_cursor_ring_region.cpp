// Repintura do anel do cursor durante o traço: com pincel grande e pressão leve, só as faixas do
// anel e o trecho carimbado são repintados, e a tela continua igual à repintura completa.

#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_cursor_region.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"

#include <QApplication>
#include <QImage>
#include <QPaintEvent>
#include <QPainter>
#include <QPointingDevice>
#include <QScreen>
#include <QTabletEvent>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace Draw;

namespace {

long long RegionArea(const QRegion& region) {
    long long area = 0;
    for (const QRect& rect : region) {
        area += static_cast<long long>(rect.width()) * rect.height();
    }
    return area;
}

long long RectArea(const QRect& rect) {
    return static_cast<long long>(rect.width()) * rect.height();
}

// O quadrado do anel como CanvasStrokeHandler::CalculateCursorScreenRect o calcula.
QRect RingBounds(QPointF cursor, double screen_radius) {
    const QPoint center(static_cast<int>(std::round(cursor.x())), static_cast<int>(std::round(cursor.y())));
    const int reach = static_cast<int>(std::ceil(screen_radius)) + kCursorRingMarginPx;
    return QRect(center.x() - reach, center.y() - reach, 2 * reach + 1, 2 * reach + 1);
}

// Teste 1: todo pixel que o desenho do anel toca cai dentro da região, com o cursor em posição
// fracionária, em vários raios e zooms. (O anel é desenhado pela função real do programa.)
void TestRegionCoversEveryRingPixel() {
    constexpr int kImageSide = 1400;
    constexpr double kCenter = 700.0;
    constexpr double kSmallestBandedRingPx = 520.0;   // anel menor que isso é repintado como quadrado
    const QRgb background = qRgb(90, 140, 200);
    const double brush_sizes[] = {520.0, 601.0, 777.5, 1290.0};
    const double zooms[] = {1.0, 2.0, 0.5};
    const double offsets[] = {-0.5, -0.26, 0.0, 0.33, 0.49};
    int rings = 0;
    for (const double zoom : zooms) {
        for (const double brush_size : brush_sizes) {
            const double screen_radius = brush_size * zoom / 2;
            if (screen_radius > kCenter - 2 * kCursorRingMarginPx || 2 * screen_radius < kSmallestBandedRingPx) {
                continue;   // não cabe na imagem de teste, ou é pequeno demais para virar faixas
            }
            for (const double dx : offsets) {
                for (const double dy : offsets) {
                    const QPointF cursor(kCenter + dx, kCenter + dy);
                    QImage image(kImageSide, kImageSide, QImage::Format_RGB32);
                    image.fill(background);
                    {
                        QPainter painter(&image);
                        painter.setRenderHint(QPainter::Antialiasing, true);
                        painter.scale(zoom, zoom);
                        CanvasOverlayRenderer::DrawBrushCursor(
                            painter, zoom, Vec2(cursor.x() / zoom, cursor.y() / zoom), brush_size);
                    }
                    const QRect bounds = RingBounds(cursor, screen_radius);
                    const QRegion region = CursorRingRegion(bounds);
                    assert(region.rectCount() > 1);
                    assert(bounds.contains(region.boundingRect()));
                    assert(RegionArea(region) * 2 < RectArea(bounds));
                    for (int y = 0; y < kImageSide; ++y) {
                        const QRgb* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                        for (int x = 0; x < kImageSide; ++x) {
                            assert(row[x] == background || region.contains(QPoint(x, y)));
                        }
                    }
                    ++rings;
                }
            }
        }
    }
    assert(rings > 0);
    std::cout << "Teste 1: a região cobre todo pixel do anel em " << rings << " anéis. OK" << std::endl;
}

// Teste 2: quando usar as faixas e quando ficar no retângulo.
void TestRegionOnlyWhenItShrinksTheArea() {
    const QRect small_ring = RingBounds(QPointF(300, 300), 80.0);
    const QRect big_ring = RingBounds(QPointF(700, 700), 500.0);
    const QRect big_ring_moved = big_ring.translated(9, -6);
    const QRect small_stamp(690, 690, 30, 30);

    // Anel pequeno: o retângulo que junta tudo, como sempre foi.
    const QRegion small = StrokeRepaintRegion(QRect(290, 290, 20, 20), small_ring, small_ring.translated(4, 4));
    assert(small.rectCount() == 1);
    assert(small.boundingRect() == small_ring.united(small_ring.translated(4, 4)));

    // Anel grande, carimbo pequeno: faixas dos dois anéis mais o carimbo, bem menos que o retângulo.
    const QRegion light = StrokeRepaintRegion(small_stamp, big_ring, big_ring_moved);
    const QRect whole = big_ring.united(big_ring_moved);
    assert(light.rectCount() > 1);
    assert(RegionArea(light) * 2 <= RectArea(whole));
    assert(light.intersected(small_stamp) == QRegion(small_stamp));
    assert(light.intersected(CursorRingRegion(big_ring)) == CursorRingRegion(big_ring));
    assert(light.intersected(CursorRingRegion(big_ring_moved)) == CursorRingRegion(big_ring_moved));
    assert(whole.contains(light.boundingRect()));

    // Sem anel anterior e sem carimbo: só o anel novo.
    assert(StrokeRepaintRegion(QRect(), big_ring, QRect()) == CursorRingRegion(big_ring));

    // Anel grande, carimbo do tamanho do anel: a região não reduz nada, fica o retângulo.
    const QRegion full = StrokeRepaintRegion(big_ring.adjusted(2, 2, -2, -2), big_ring, big_ring_moved);
    assert(full.rectCount() == 1);
    assert(full.boundingRect() == whole);
    (void)small; (void)light; (void)full; (void)whole;
    std::cout << "Teste 2: faixas só quando reduzem a área repintada. OK" << std::endl;
}

constexpr int kCanvasPx = 700;
constexpr int kWidgetW = 760;
constexpr int kWidgetH = 640;

std::shared_ptr<Canvas> MakeDocument() {
    constexpr int kRedSlope = 6;
    constexpr int kGreenSlope = 7;
    auto canvas = std::make_shared<Canvas>(kCanvasPx, kCanvasPx, 300.0);
    canvas->AddLayer("Top", LayerType::Raster);
    Layer* base = canvas->GetLayer(0);
    for (int y = 0; y < kCanvasPx; ++y) {
        for (int x = 0; x < kCanvasPx; ++x) {
            base->Grid().SetPixel(x, y, Color32(static_cast<uint8_t>(40 + x / kRedSlope),
                                                static_cast<uint8_t>(60 + y / kGreenSlope), 170, 255));
        }
    }
    base->BumpRevision();
    canvas->SetActiveLayerIndex(1);
    return canvas;
}

void SendTablet(QWidget& target, QEvent::Type type, QPointF pos, double pressure, Qt::MouseButtons buttons) {
    QTabletEvent event(type, QPointingDevice::primaryPointingDevice(), pos, pos, pressure, 0, 0, 0, 0, 0,
                       Qt::NoModifier, Qt::LeftButton, buttons);
    QApplication::sendEvent(&target, &event);
}

// Guarda a região de cada paintEvent do widget enquanto `recording` (fora das capturas do teste).
class PaintRecorder : public QObject {
public:
    std::vector<QRegion> regions;
    bool recording = false;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (recording && event->type() == QEvent::Paint) {
            regions.push_back(static_cast<QPaintEvent*>(event)->region());
        }
        return QObject::eventFilter(watched, event);
    }
};

QImage ScreenContents(CanvasWidget& widget) {
    return widget.screen()->grabWindow(widget.winId()).toImage().convertToFormat(QImage::Format_RGB32);
}

QImage FullRepaint(CanvasWidget& widget) {
    return widget.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

QPointF StrokePoint01(double t) {
    constexpr double kWave = 30.0;
    constexpr double kWaveTurns = 7.0;
    const QPointF from(kWidgetW * 0.4, kWidgetH * 0.4);
    const QPointF to(kWidgetW * 0.6, kWidgetH * 0.6);
    return from + (to - from) * t + QPointF(0.3, kWave * std::sin(t * kWaveTurns));
}

// O que cada passo do traço deve repintar.
enum class Repaint {
    Bands,      // as faixas dos anéis mais o carimbo
    StampOnly,  // o anel é maior que a janela: só o carimbo aparece
    WholeRect,  // o retângulo que junta tudo, como sempre foi (100% ou vista girada)
};

struct RingView {
    float zoom;
    float rotation_deg;
    bool flipped;
    double brush_size;
    Repaint expected;
};

// Teste 3: pincel grande com pressão leve e vista ampliada. A cada evento do traço a tela
// (repinturas parciais, em faixas) é igual ao widget repintado inteiro: o anel antigo some, o novo
// aparece e o carimbo também. No fim do traço, com ou sem giro, a tela é a repintura completa.
void TestScreenMatchesFullRepaintWithBigRing() {
    constexpr double kLightPressure = 0.08;
    constexpr int kSteps = 14;
    const RingView views[] = {
        {4.0f, 0.0f, false, 140.0, Repaint::Bands},     {2.0f, 0.0f, false, 290.0, Repaint::Bands},
        {2.0f, 0.0f, true, 290.0, Repaint::Bands},      {8.0f, 0.0f, false, 400.0, Repaint::StampOnly},
        {3.0f, 20.0f, false, 190.0, Repaint::WholeRect}, {1.0f, 0.0f, false, 560.0, Repaint::WholeRect}};
    for (const RingView& setup : views) {
        const bool rotated = setup.rotation_deg != 0.0f;
        BrushEngine engine;
        Renderer renderer{2};
        CanvasWidget widget(MakeDocument(), engine, renderer);
        widget.resize(kWidgetW, kWidgetH);
        widget.show();
        QApplication::processEvents();
        widget.SetActiveTool(ToolId::Brush);
        BrushParams params;
        params.size = setup.brush_size;
        params.min_size_ratio = 0.0;
        engine.SetParams(params);
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(20, 240, 30, 255));
        widget.SetZoom(setup.zoom);
        widget.SetRotationDegrees(setup.rotation_deg);
        if (setup.flipped) {
            widget.ToggleFlip();
        }
        widget.RecompositeAll();
        QApplication::processEvents();

        PaintRecorder recorder;
        widget.installEventFilter(&recorder);
        const QImage before = ScreenContents(widget);
        SendTablet(widget, QEvent::TabletPress, StrokePoint01(0.0), kLightPressure, Qt::LeftButton);
        QApplication::processEvents();
        for (int i = 1; i <= kSteps; ++i) {
            recorder.recording = true;
            SendTablet(widget, QEvent::TabletMove, StrokePoint01(static_cast<double>(i) / kSteps), kLightPressure,
                       Qt::LeftButton);
            QApplication::processEvents();
            recorder.recording = false;
            // Com a vista girada o Qt não pinta um recorte igual ao todo (já era assim).
            assert(rotated || ScreenContents(widget) == FullRepaint(widget));
        }
        assert(engine.StrokeDabCount() > 0);
        assert(ScreenContents(widget) != before);

        // Ampliada e sem giro, cada passo repinta bem menos que a janela; com o anel na tela, em
        // faixas. Em 100% e com a vista girada: um retângulo só, como antes.
        assert(recorder.regions.size() == static_cast<size_t>(kSteps));
        for (const QRegion& region : recorder.regions) {
            if (setup.expected == Repaint::WholeRect) {
                assert(region.rectCount() == 1);
                continue;
            }
            assert(RegionArea(region) * 2 <= static_cast<long long>(kWidgetW) * kWidgetH);
            assert(setup.expected != Repaint::Bands || region.rectCount() > 1);
        }

        SendTablet(widget, QEvent::TabletRelease, StrokePoint01(1.0), 0.0, Qt::NoButton);
        QApplication::processEvents();
        assert(ScreenContents(widget) == FullRepaint(widget));
        widget.removeEventFilter(&recorder);
        (void)before;
        (void)rotated;
    }
    std::cout << "Teste 3: pincel grande e pressão leve — tela igual à repintura completa a cada evento. OK"
              << std::endl;
}

// Anel do cursor em volta do centro da imagem: quantos pontos do círculo foram pintados de claro.
int LightRingPoints(bool erases) {
    constexpr int kImageSide = 200;
    constexpr double kRingDiameter = 120;
    constexpr int kSamples = 360;
    constexpr int kLightLevel = 200;
    QImage image(kImageSide, kImageSide, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter painter(&image);
    const Vec2 center(kImageSide / 2.0, kImageSide / 2.0);
    CanvasOverlayRenderer::DrawBrushCursor(painter, 1.0, center, kRingDiameter, erases);
    painter.end();

    int light = 0;
    for (int i = 0; i < kSamples; ++i) {
        const double angle = i * 2.0 * 3.14159265358979323846 / kSamples;
        const int x = static_cast<int>(std::lround(center.x + kRingDiameter / 2.0 * std::cos(angle)));
        const int y = static_cast<int>(std::lround(center.y + kRingDiameter / 2.0 * std::sin(angle)));
        // O traçado do círculo pode cair um pixel ao lado do ponto calculado: vale a vizinhança.
        int brightest = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                brightest = std::max(brightest, qGray(image.pixel(x + dx, y + dy)));
            }
        }
        if (brightest >= kLightLevel) {
            ++light;
        }
    }
    return light;
}

// Com a cor transparente o pincel apaga: o anel sai tracejado para avisar. O anel inteiro continua
// no mesmo lugar e com o mesmo tamanho (a região de repintura não muda).
void TestDashedRingWhenErasing() {
    std::cout << "[Teste 4] Anel tracejado quando o pincel vai apagar..." << std::endl;
    const int solid = LightRingPoints(false);
    const int dashed = LightRingPoints(true);
    std::cout << "  pontos claros no anel: inteiro " << solid << ", tracejado " << dashed << " (de 360)" << std::endl;
    constexpr int kMinSolidPoints = 350;       // anel inteiro: praticamente todos os pontos claros
    constexpr int kMinGapPoints = 50;          // tracejado: uma parte boa do círculo fica sem o claro
    assert(solid >= kMinSolidPoints);
    assert(dashed > kMinGapPoints && dashed <= solid - kMinGapPoints);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestRegionCoversEveryRingPixel();
    TestRegionOnlyWhenItShrinksTheArea();
    TestScreenMatchesFullRepaintWithBigRing();
    TestDashedRingWhenErasing();
    std::cout << "CursorRingRegion: todos os testes passaram." << std::endl;
    return 0;
}
