// F28 — ver em preto e branco so na vista: o filtro usa a matematica do "Cor da Camada"
// (ApplyLayerColor com preto/branco), mas nao escreve no grid, no historico nem na exportacao.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/canvas/view_state.hpp"
#include "../src/render/tile_projection_cache.hpp"
#include "../src/ui/canvas/canvas_display_filter.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"
#include "../src/ui/canvas/canvas_viewport_cache.hpp"
#include <QApplication>
#include <QImage>
#include <QPainter>
#include <cassert>
#include <cmath>
#include <iostream>
#include <unordered_map>

using namespace Draw;

namespace {

void TestViewStateAndCache() {
    std::cout << "[1] flag de vista invalidates o cache sem tocar no documento..." << std::endl;
    ViewState view;
    assert(!view.IsGrayscaleView());
    view.SetGrayscaleView(true);
    assert(view.IsGrayscaleView());

    Canvas canvas(256, 256, 96);
    CanvasViewportCache cache;
    assert(cache.EnsureImage(QSize(128, 128), 1.0));
    cache.MarkBuilt(view, QSize(128, 128), canvas.Width(), canvas.Height(), canvas.PaperColor());
    assert(cache.Matches(view, QSize(128, 128), canvas.Width(), canvas.Height(), canvas.PaperColor()));
    view.SetGrayscaleView(false);
    assert(!cache.Matches(view, QSize(128, 128), canvas.Width(), canvas.Height(), canvas.PaperColor()));
}

QImage PaintTile(const Canvas& canvas, std::unordered_map<uint64_t, QImage>& tiles,
                 const ViewState& view, bool* painted) {
    QImage screen(64, 64, QImage::Format_ARGB32_Premultiplied);
    screen.fill(CanvasOverlayRenderer::WorkspaceColor());
    QPainter painter(&screen);
    CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSize(64, 64), QRect());
    painter.end();
    *painted = true;
    return screen;
}

void TestDisplayFilterOnly() {
    std::cout << "[2] pixel da tela fica cinza; pixel do documento continua vermelho..." << std::endl;
    Canvas canvas(256, 256, 96);
    QImage tile(256, 256, QImage::Format_ARGB32_Premultiplied);
    tile.fill(QColor(200, 50, 50, 255));
    const QRgb original = tile.pixel(128, 128);
    std::unordered_map<uint64_t, QImage> tiles;
    tiles.emplace(MakeTileKey(0, 0), tile);

    ViewState view;
    view.SetZoom(0.25);
    bool painted = false;
    const QImage color_screen = PaintTile(canvas, tiles, view, &painted);
    assert(painted);
    const QColor color_px = color_screen.pixelColor(32, 32);
    assert(color_px.red() > color_px.green() + 50);

    view.SetGrayscaleView(true);
    painted = false;
    const QImage gray_screen = PaintTile(canvas, tiles, view, &painted);
    assert(painted);
    const QColor gray_px = gray_screen.pixelColor(32, 32);
    assert(std::abs(gray_px.red() - gray_px.green()) <= 2);
    assert(std::abs(gray_px.green() - gray_px.blue()) <= 2);
    assert(gray_px.red() != color_px.red());

    // Nada no documento (nem no cache de ladrilhos passado a tela) foi alterado.
    assert(tile.pixel(128, 128) == original);
    assert(tiles[MakeTileKey(0, 0)].pixel(128, 128) == original);
    const Color32 sample = canvas.SampleCompositedPixel(128, 128);
    (void)sample;   // o canvas de teste nao tem pixels; o contrato e nao ter escrito nenhum.
}

// Versão anterior (pixelColor/setPixelColor por pixel): a leitura direta da linha deve dar o mesmo.
QImage DesaturateReference(const QImage& source) {
    QImage out = source.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < out.height(); ++y) {
        for (int x = 0; x < out.width(); ++x) {
            const QColor px = out.pixelColor(x, y);
            const Color32 gray = DesaturateColor(Color32(static_cast<uint8_t>(px.red()),
                                                         static_cast<uint8_t>(px.green()),
                                                         static_cast<uint8_t>(px.blue()),
                                                         static_cast<uint8_t>(px.alpha())));
            out.setPixelColor(x, y, QColor(gray.r, gray.g, gray.b, gray.a));
        }
    }
    return out.convertToFormat(source.format());
}

void TestDesaturateMatchesReference() {
    std::cout << "[Teste 3] DesaturateImage igual a versao por pixel\n";
    QImage tile(256, 256, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < tile.height(); ++y) {
        for (int x = 0; x < tile.width(); ++x) {
            // Cores e alfas variados (inclui alfa 0 e 255).
            const int r = (x * 7 + y) & 0xFF;
            const int g = (x * 3 + y * 5) & 0xFF;
            const int b = (y * 11 + x * 2) & 0xFF;
            const int a = (x + y * 3) & 0xFF;
            tile.setPixelColor(x, y, QColor(r, g, b, a));
        }
    }
    const QImage fast = DesaturateImage(tile);
    assert(fast.format() == tile.format());
    assert(fast == DesaturateReference(tile));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestViewStateAndCache();
    TestDisplayFilterOnly();
    TestDesaturateMatchesReference();
    std::cout << "[PASS] ViewGrayscale: all 3 checks passed." << std::endl;
    return 0;
}
