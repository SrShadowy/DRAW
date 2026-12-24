// Vista do canvas pela placa de vídeo (BETA): quando ela entra, e que a imagem dela fica perto da
// do caminho de sempre. Sem OpenGL na plataforma o teste confere só a regra e a volta ao de sempre.
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/tiles/tile.hpp"
#include "../src/render/tile_projection_cache.hpp"
#include "../src/ui/canvas/canvas_gpu_view.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"
#include "../src/ui/canvas/tile_reduction.hpp"

#include <QApplication>
#include <QPainter>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheetW = 1024;
constexpr int kSheetH = 768;
const QSize kWindow(800, 600);
constexpr double kTiltRad = 0.3;
// Filtros de escala diferentes: a média por canal fica abaixo de 1 nível na folha de degradê
// (medido: 0,5–0,6). O teto pega imagem errada (virada, canais trocados, folha fora do lugar).
constexpr double kMaxMeanChannelDiff = 3.0;

CanvasGpuView::TileCache MakeTiles() {
    CanvasGpuView::TileCache tiles;
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            QImage image(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < Tile::SIZE; ++y) {
                auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    row[x] = qRgba(gx / 4, gy / 3, 255 - gx / 4, 0xFF);   // vermelho cresce para a direita
                }
            }
            tiles.emplace(MakeTileKey(tx, ty), std::move(image));
        }
    }
    return tiles;
}

QImage PaintedBySoftware(const CanvasGpuView::TileCache& tiles, const Canvas& canvas, const ViewState& view) {
    QImage image(kWindow, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(kWindow), QRect());
    return image;
}

double MeanChannelDiff(const QImage& a, const QImage& b) {
    qint64 total = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* row_a = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* row_b = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            total += std::abs(qRed(row_a[x]) - qRed(row_b[x])) + std::abs(qGreen(row_a[x]) - qGreen(row_b[x])) +
                     std::abs(qBlue(row_a[x]) - qBlue(row_b[x]));
        }
    }
    constexpr double kChannels = 3.0;
    return static_cast<double>(total) / (kChannels * a.width() * a.height());
}

void TestWhenTheGpuEnters() {
    Canvas canvas(kSheetW, kSheetH, 300.0);
    ViewState zoomed_out;
    zoomed_out.SetZoom(0.5);
    ViewState exact;
    ViewState tilted;
    tilted.rotation_rad = kTiltRad;
    ViewState zoomed_in;
    zoomed_in.SetZoom(2.0);
    ViewState gray = zoomed_out;
    gray.SetGrayscaleView(true);

    CanvasGpuView::SetEnabled(false);
    // Com DRAW_GPU_VIEW=1 (a suíte rodando no modo da placa) a opção fica ligada de qualquer jeito.
    const bool forced = qEnvironmentVariableIntValue(CanvasGpuView::kForceEnvironmentVariable) != 0;
    assert(CanvasGpuView::WantsGpu(zoomed_out, canvas) == forced);   // desligada de fábrica: nunca entra
    assert(CanvasGpuView::WantsGpu(tilted, canvas) == forced);

    CanvasGpuView::SetEnabled(true);
    assert(CanvasGpuView::WantsGpu(zoomed_out, canvas));
    assert(CanvasGpuView::WantsGpu(tilted, canvas));
    assert(!CanvasGpuView::WantsGpu(exact, canvas));        // 100% sem giro: o de sempre é uma cópia
    assert(!CanvasGpuView::WantsGpu(zoomed_in, canvas));
    assert(!CanvasGpuView::WantsGpu(gray, canvas));         // preto e branco fica no de sempre
    canvas.SetPaperColor(Color32(0, 0, 0, 0));
    assert(!CanvasGpuView::WantsGpu(zoomed_out, canvas));   // papel transparente também
    CanvasGpuView::SetEnabled(false);
}

void TestImageCloseToSoftware() {
    const CanvasGpuView::TileCache tiles = MakeTiles();
    const Canvas canvas(kSheetW, kSheetH, 300.0);
    ViewState views[3];
    views[0].SetZoom(0.5);
    views[1].rotation_rad = kTiltRad;
    views[2].SetZoom(0.7);
    views[2].rotation_rad = -kTiltRad;
    views[2].flip_horizontal = true;
    views[2].SetPan(Vec2(40.0, -25.0));

    for (const ViewState& view : views) {
        const QImage software = PaintedBySoftware(tiles, canvas, view);
        QImage gpu(kWindow, QImage::Format_ARGB32_Premultiplied);
        if (!CanvasGpuView::RenderWithGpu(gpu, tiles, canvas, view, kWindow)) {
            std::cout << "  sem OpenGL nesta plataforma: comparacao de imagem pulada\n";
            return;
        }
        const double diff = MeanChannelDiff(software, gpu);
        std::cout << "  diferenca media por canal: " << diff << "\n";
        assert(diff < kMaxMeanChannelDiff);
    }
}

// Com a opção ligada, o que o cache da vista recebe é uma imagem válida, com ou sem placa.
void TestBuildAlwaysDraws() {
    const CanvasGpuView::TileCache tiles = MakeTiles();
    const Canvas canvas(kSheetW, kSheetH, 300.0);
    ViewState view;
    view.SetZoom(0.5);
    CanvasGpuView::SetEnabled(true);
    QImage built(kWindow, QImage::Format_ARGB32_Premultiplied);
    built.fill(Qt::magenta);
    CanvasGpuView::BuildViewportImage(built, tiles, canvas, view, kWindow);
    CanvasGpuView::SetEnabled(false);
    assert(MeanChannelDiff(PaintedBySoftware(tiles, canvas, view), built) < kMaxMeanChannelDiff);
}

int MaxChannelDiff(const QImage& a, const QImage& b) {
    int worst = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* row_a = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* row_b = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            worst = std::max({worst, std::abs(qRed(row_a[x]) - qRed(row_b[x])),
                              std::abs(qGreen(row_a[x]) - qGreen(row_b[x])),
                              std::abs(qBlue(row_a[x]) - qBlue(row_b[x]))});
        }
    }
    return worst;
}

uint32_t NextNoise(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

// Manchas e linhas finas com transparência: o pior caso para trocar de nível sem ninguém notar.
CanvasGpuView::TileCache MakeBusyTiles() {
    CanvasGpuView::TileCache tiles = MakeTiles();
    uint32_t state = 7;
    for (auto& [key, image] : tiles) {
        for (int y = 0; y < Tile::SIZE; ++y) {
            auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < Tile::SIZE; ++x) {
                const uint32_t noise = NextNoise(state);
                const bool line = (x + 2 * y) % 23 == 0;
                row[x] = line ? qRgba(0, 0, 0, 0xFF)
                              : qPremultiply(qRgba(noise & 0xFF, (noise >> 8) & 0xFF, x % 256, noise >> 16));
            }
        }
    }
    return tiles;
}

void TestReduceTile() {
    assert(TileReductionForScale(1.0) == 0 && TileReductionForScale(0.51) == 0);
    assert(TileReductionForScale(0.5) == 1 && TileReductionForScale(0.26) == 1);
    assert(TileReductionForScale(0.25) == 2);
    assert(TileReductionForScale(0.01) == kMaxTileReduction);

    constexpr int kSide = 32;
    std::vector<uint32_t> level(kSide * kSide);
    uint32_t state = 3;
    for (uint32_t& pixel : level) {
        pixel = NextNoise(state) ^ (NextNoise(state) << 16);
    }
    const std::vector<uint32_t> source = level;
    int side = kSide;
    for (int reduction = 1; reduction <= kMaxTileReduction; ++reduction) {
        const int half = side / 2;
        std::vector<uint32_t> expected(static_cast<size_t>(half) * half);
        for (int y = 0; y < half; ++y) {
            for (int x = 0; x < half; ++x) {
                uint32_t mean = 0;
                for (int shift = 0; shift < 32; shift += 8) {
                    uint32_t sum = 2;   // arredonda
                    for (const int at : {2 * y * side + 2 * x, 2 * y * side + 2 * x + 1, (2 * y + 1) * side + 2 * x,
                                         (2 * y + 1) * side + 2 * x + 1}) {
                        sum += (level[at] >> shift) & 0xFF;
                    }
                    mean |= (sum / 4) << shift;
                }
                expected[y * half + x] = mean;
            }
        }
        std::vector<uint32_t> reduced(expected.size());
        ReduceTile(source.data(), kSide, reduction, reduced.data());
        assert(reduced == expected);
        level = expected;
        side = half;
    }
}

// A mesma vista com os ladrilhos inteiros na placa e com eles já reduzidos; e, ao aproximar depois, a
// textura pequena não pode continuar em uso (sairia borrado).
void TestReducedTilesLookTheSame() {
    // Medido (RX 9070 XT e Radeon integrada): máxima 2, média até 0,16, com e sem giro. Girada, a placa
    // pode escolher um nível vizinho: ali vale a média.
    constexpr int kMaxLevelDiff = 3;
    constexpr double kMaxTiltedMean = 1.0;
    const CanvasGpuView::TileCache whole = MakeBusyTiles();
    const Canvas canvas(kSheetW, kSheetH, 300.0);
    const auto render = [&](const CanvasGpuView::TileCache& tiles, float zoom, double rotation, QImage& out) {
        ViewState view;
        view.SetZoom(zoom);
        view.rotation_rad = rotation;
        out = QImage(kWindow, QImage::Format_ARGB32_Premultiplied);
        return CanvasGpuView::RenderWithGpu(out, tiles, canvas, view, kWindow);
    };
    for (const double rotation : {0.0, kTiltRad}) {
        for (const float zoom : {0.5f, 0.4f, 0.25f, 0.2f, 0.125f, 0.1f}) {
            QImage from_whole;
            QImage close_up;
            // Fora da escala reduzida e com a folha inteira à vista: todas as texturas ficam inteiras.
            if (!render(whole, 0.55f, rotation, close_up) || !render(whole, zoom, rotation, from_whole)) {
                std::cout << "  sem OpenGL nesta plataforma: ladrilhos reduzidos pulados\n";
                return;
            }
            CanvasGpuView::TileCache repainted;   // mesmos pixels, imagens novas: a placa recebe de novo
            for (const auto& [key, image] : whole) {
                repainted.emplace(key, image.copy());
            }
            QImage from_reduced;
            QImage close_up_again;
            const bool drew = render(repainted, zoom, rotation, from_reduced) &&
                              render(repainted, 0.55f, rotation, close_up_again);
            assert(drew);
            const double mean = MeanChannelDiff(from_whole, from_reduced);
            const int worst = MaxChannelDiff(from_whole, from_reduced);
            std::cout << "  reduzido, zoom " << zoom << ", giro " << rotation << ": media " << mean << ", maxima "
                      << worst << "\n";
            assert(rotation == 0.0 ? worst <= kMaxLevelDiff : mean < kMaxTiltedMean);
            assert(close_up == close_up_again);
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TestWhenTheGpuEnters();
    TestImageCloseToSoftware();
    TestBuildAlwaysDraws();
    TestReduceTile();
    TestReducedTilesLookTheSame();
    std::cout << "GpuView: OK\n";
    return 0;
}
