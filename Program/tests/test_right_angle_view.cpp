// Vista espelhada ou girada em 90°, 180° e 270°: tem de ser a vista reta virada, pixel por pixel (ao
// reduzir, a menos de um passo do filtro), e o pedaço repintado tem de casar com a tela inteira.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/canvas/view_state.hpp"
#include "../src/core/tiles/tile.hpp"
#include "../src/render/tile_projection_cache.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"
#include <QApplication>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <unordered_map>
#include <utility>

using namespace Draw;

namespace {

constexpr int kSheetW = 400;
constexpr int kSheetH = 300;
// Ao reduzir, o filtro do Qt mistura vizinhos em passos de 1/16, contados do começo do trecho: entre a
// faixa e a tela inteira pode sobrar um passo. Nos outros zooms, nada.
constexpr int kFilterStep = 255 / 16;
using Tiles = std::unordered_map<uint64_t, QImage>;

// Cada pixel diferente dos vizinhos: qualquer reamostragem ou pixel fora do lugar aparece.
Tiles MakeTiles() {
    Tiles tiles;
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            QImage image(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    image.setPixel(x, y, qRgb((gx * 97) & 0xFF, (gy * 61) & 0xFF, ((gx + gy) * 37) & 0xFF));
                }
            }
            tiles.emplace(MakeTileKey(tx, ty), image);
        }
    }
    return tiles;
}

int Delta(QRgb a, QRgb b) {
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
}

QImage Paint(const Tiles& tiles, const Canvas& canvas, const ViewState& view, QSize window, int scale,
             const QRect& part = QRect()) {
    QImage screen(window * scale, QImage::Format_ARGB32_Premultiplied);
    screen.setDevicePixelRatio(scale);
    screen.fill(Qt::magenta);
    QPainter painter(&screen);
    CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(window), part);
    painter.end();
    return screen;
}

void TestSameAsUprightView(const Tiles& tiles, const Canvas& canvas) {
    std::cout << "[1] virada = a vista reta virada, e o pedaço = a tela inteira" << std::endl;
    const QRect part(31, 45, 150, 140);   // mais alto que uma faixa
    for (const QSize window : {QSize(320, 240), QSize(321, 243)}) {
        for (const double zoom : {1.0, 0.45, 2.0, 4.0}) {
            for (const int scale : {1, 2}) {
                for (int turns = 0; turns < 4; ++turns) {
                    for (const bool flipped : {false, true}) {
                        ViewState upright;
                        upright.SetZoom(zoom);
                        upright.pan = Vec2(13.0, -8.0);
                        ViewState view = upright;
                        view.flip_horizontal = flipped;
                        view.SetRotation(DegToRad(90.0 * turns));
                        // O mesmo deslocamento da folha, virado: primeiro o espelho, depois o giro.
                        Vec2 pan(flipped ? -upright.pan.x : upright.pan.x, upright.pan.y);
                        for (int i = 0; i < turns; ++i) {
                            pan = Vec2(-pan.y, pan.x);
                        }
                        view.pan = pan;

                        const QSize upright_window = turns % 2 == 0 ? window : window.transposed();
                        const QImage straight = Paint(tiles, canvas, upright, upright_window, scale);
                        const QImage turned = Paint(tiles, canvas, view, window, scale);
                        int worst = 0;
                        for (int y = 0; y < straight.height(); ++y) {
                            for (int x = 0; x < straight.width(); ++x) {
                                QPoint at(flipped ? straight.width() - 1 - x : x, y);
                                int height = straight.height();
                                int width = straight.width();
                                for (int i = 0; i < turns; ++i) {
                                    at = QPoint(height - 1 - at.y(), at.x());
                                    std::swap(width, height);
                                }
                                worst = std::max(worst, Delta(turned.pixel(at), straight.pixel(x, y)));
                            }
                        }
                        const QImage piece = Paint(tiles, canvas, view, window, scale, part);
                        const QRect physical(part.topLeft() * scale, part.size() * scale);
                        int worst_piece = 0;
                        for (int y = physical.top(); y <= physical.bottom(); ++y) {
                            for (int x = physical.left(); x <= physical.right(); ++x) {
                                worst_piece = std::max(worst_piece, Delta(piece.pixel(x, y), turned.pixel(x, y)));
                            }
                        }
                        const int allowed = zoom < 1.0 ? kFilterStep : 0;
                        assert(worst <= allowed && worst_piece <= allowed);
                        if (turns != 0 || flipped) {   // a reta conta com o recorte de quem chama
                            assert(piece.pixelColor(0, 0) == QColor(Qt::magenta));
                        }
                    }
                }
            }
        }
    }
}

// Sem depender da vista reta: o pixel do documento está onde o ViewState diz.
void TestPixelsWhereTheViewSays(const Tiles& tiles, const Canvas& canvas) {
    std::cout << "[2] cada pixel cai onde o cursor o encontra" << std::endl;
    const QSize window(320, 240);
    const Vec2 center(window.width() / 2.0, window.height() / 2.0);
    for (int turns = 0; turns < 4; ++turns) {
        for (const bool flipped : {false, true}) {
            ViewState view;
            view.flip_horizontal = flipped;
            view.SetRotation(DegToRad(90.0 * turns));
            const QImage screen = Paint(tiles, canvas, view, window, 1);
            for (const QPoint doc : {QPoint(200, 150), QPoint(255, 130), QPoint(256, 130), QPoint(170, 256)}) {
                const Vec2 at = view.CanvasToScreen(Vec2(doc.x() + 0.5, doc.y() + 0.5), center, kSheetW, kSheetH);
                const QImage& tile = tiles.at(MakeTileKey(doc.x() / Tile::SIZE, doc.y() / Tile::SIZE));
                assert(screen.pixel(static_cast<int>(at.x), static_cast<int>(at.y)) ==
                       tile.pixel(doc.x() % Tile::SIZE, doc.y() % Tile::SIZE));
            }
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const Tiles tiles = MakeTiles();
    const Canvas canvas(kSheetW, kSheetH, 300.0);
    TestSameAsUprightView(tiles, canvas);
    TestPixelsWhereTheViewSays(tiles, canvas);
    std::cout << "RightAngleView: OK" << std::endl;
    return 0;
}
