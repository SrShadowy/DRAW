// Sonda de medição da tela (não é teste do CTest): quanto custa montar a vista do canvas pelo
// caminho de sempre (QPainter em memória) e pela placa de vídeo (CanvasGpuView, já com a leitura de
// volta), e o quanto as duas imagens diferem. A folha de teste é um degradê ondulado, sem cor chapada.
//
// Uso: view_bench_probe [largura altura]  (folha; padrão 3840 2160)   (com QT_QPA_PLATFORM=offscreen não há OpenGL: mede só o caminho de sempre)
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/canvas/view_state.hpp"
#include "../src/core/tiles/tile.hpp"
#include "../src/render/tile_projection_cache.hpp"
#include "../src/ui/canvas/canvas_gpu_view.hpp"
#include "../src/ui/canvas/canvas_overlay_renderer.hpp"

#include <QApplication>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

using namespace Draw;

namespace {

constexpr int kDefaultSheetW = 3840;
constexpr int kDefaultSheetH = 2160;
// Lados da folha medida: os de fábrica ou os dois primeiros argumentos.
int kSheetW = kDefaultSheetW;
int kSheetH = kDefaultSheetH;
constexpr int kRepeats = 9;
constexpr double kFitMargin = 0.95;
constexpr double kTiltDeg = 15.0;

using Clock = std::chrono::steady_clock;
using TileCache = std::unordered_map<uint64_t, QImage>;

struct Scene {
    const char* name;
    QSize window;
    double zoom;   // 0 = folha inteira na janela
    double tilt_deg;
    bool flipped = false;
};

double Ms(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

double Median(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

// Folha pintada por inteiro com um degradê ondulado (o filtro de escala tem o que fazer).
TileCache MakeTiles() {
    TileCache tiles;
    for (int ty = 0; ty * Tile::SIZE < kSheetH; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheetW; ++tx) {
            QImage image(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < Tile::SIZE; ++y) {
                auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    row[x] = qRgba(static_cast<int>(128 + 100 * std::sin(gx / 37.0)),
                                   static_cast<int>(128 + 100 * std::sin(gy / 53.0)), ((gx + gy) / 16) & 0xFF, 0xFF);
                }
            }
            tiles.emplace(MakeTileKey(tx, ty), std::move(image));
        }
    }
    return tiles;
}

ViewState ViewFor(const Scene& scene) {
    ViewState view;
    const double fit = std::min(scene.window.width() / static_cast<double>(kSheetW),
                                scene.window.height() / static_cast<double>(kSheetH)) * kFitMargin;
    view.SetZoom(scene.zoom > 0.0 ? scene.zoom : fit);
    view.SetRotation(DegToRad(scene.tilt_deg));
    view.flip_horizontal = scene.flipped;
    return view;
}

// O caminho de hoje: o mesmo PaintCanvasContent que monta o cache da vista.
double MeasureCpu(const TileCache& tiles, const Canvas& canvas, const Scene& scene, QImage& out) {
    const ViewState view = ViewFor(scene);
    out = QImage(scene.window, QImage::Format_ARGB32_Premultiplied);
    std::vector<double> samples;
    for (int i = 0; i < kRepeats; ++i) {
        const auto t0 = Clock::now();
        QPainter painter(&out);
        CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(scene.window), QRect());
        painter.end();
        samples.push_back(Ms(t0, Clock::now()));
    }
    return Median(samples);
}

struct PixelDiff {
    int max_channel = 0;
    double mean_channel = 0.0;
};

PixelDiff Compare(const QImage& a, const QImage& b) {
    PixelDiff diff;
    qint64 total = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* row_a = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* row_b = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const int delta = std::max({std::abs(qRed(row_a[x]) - qRed(row_b[x])),
                                        std::abs(qGreen(row_a[x]) - qGreen(row_b[x])),
                                        std::abs(qBlue(row_a[x]) - qBlue(row_b[x]))});
            diff.max_channel = std::max(diff.max_channel, delta);
            total += delta;
        }
    }
    diff.mean_channel = static_cast<double>(total) / (static_cast<double>(a.width()) * a.height());
    return diff;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    if (argc > 1 && std::strcmp(argv[1], "--smoke") == 0) {
        kSheetW = 256;
        kSheetH = 256;
        const TileCache tiles = MakeTiles();
        const Canvas canvas(kSheetW, kSheetH, 300.0);
        ViewState view;
        view.SetZoom(0.5);
        view.rotation_rad = kTiltDeg * Draw::kPi / 180.0;
        const QSize window(160, 120);
        QImage image(window, QImage::Format_ARGB32_Premultiplied);
        CanvasGpuView::SetEnabled(true);
        const bool drew_gpu = CanvasGpuView::RenderWithGpu(image, tiles, canvas, view, window);
        QPainter painter(&image);
        CanvasOverlayRenderer::PaintCanvasContent(painter, tiles, canvas, view, QSizeF(window), QRect());
        painter.end();
        std::printf("view_bench_probe smoke: folha %dx%d, placa %s\n", kSheetW, kSheetH, drew_gpu ? "sim" : "nao");
        return 0;
    }
    if (argc > 2) {
        kSheetW = std::atoi(argv[1]);
        kSheetH = std::atoi(argv[2]);
    }
    std::printf("folha %d x %d\n", kSheetW, kSheetH);
    const TileCache tiles = MakeTiles();
    const Canvas canvas(kSheetW, kSheetH, 300.0);

    const Scene scenes[] = {
        {"1920x1080 folha inteira", QSize(1920, 1080), 0.0, 0.0},
        {"1920x1080 100%", QSize(1920, 1080), 1.0, 0.0},
        {"1920x1080 250%", QSize(1920, 1080), 2.5, 0.0},
        {"1920x1080 100% girada", QSize(1920, 1080), 1.0, kTiltDeg},
        {"2560x1440 folha inteira", QSize(2560, 1440), 0.0, 0.0},
        {"2560x1440 100%", QSize(2560, 1440), 1.0, 0.0},
        {"2560x1440 250%", QSize(2560, 1440), 2.5, 0.0},
        {"2560x1440 100% girada", QSize(2560, 1440), 1.0, kTiltDeg},
        {"2560x1440 100% 90 graus", QSize(2560, 1440), 1.0, 90.0},
        {"2560x1440 100% 180 graus", QSize(2560, 1440), 1.0, 180.0},
        {"2560x1440 100% espelhada", QSize(2560, 1440), 1.0, 0.0, true},
        {"2560x1440 inteira 90 graus", QSize(2560, 1440), 0.0, 90.0},
        {"3840x2160 100%", QSize(3840, 2160), 1.0, 0.0},
        {"3840x2160 100% girada", QSize(3840, 2160), 1.0, kTiltDeg},
    };

    // A primeira chamada cria o contexto e envia os ladrilhos; fica fora das medições.
    QImage warmup(scenes[0].window, QImage::Format_ARGB32_Premultiplied);
    const auto warm0 = Clock::now();
    const bool has_gpu = CanvasGpuView::RenderWithGpu(warmup, tiles, canvas, ViewFor(scenes[0]), scenes[0].window);
    if (has_gpu) {
        std::printf("primeira vista pela placa (contexto + %zu ladrilhos): %.2f ms\n", tiles.size(),
                    Ms(warm0, Clock::now()));
    } else {
        std::printf("a placa não desenhou a primeira vista (sem OpenGL, ou folha acima do teto de ladrilhos): só o caminho de sempre\n");
    }
    CanvasGpuView::SetEnabled(true);

    std::printf("%-26s %9s %9s %9s %9s  %s\n", "cena", "hoje ms", "placa ms", "dif max", "dif media",
                "quem desenha com a opcao ligada");
    for (const Scene& scene : scenes) {
        QImage cpu_image;
        const double cpu_ms = MeasureCpu(tiles, canvas, scene, cpu_image);
        if (!has_gpu) {
            std::printf("%-26s %9.2f\n", scene.name, cpu_ms);
            continue;
        }
        const ViewState view = ViewFor(scene);
        QImage gpu_image(scene.window, QImage::Format_ARGB32_Premultiplied);
        std::vector<double> samples;
        for (int i = 0; i < kRepeats; ++i) {
            const auto t0 = Clock::now();
            const bool drew = CanvasGpuView::RenderWithGpu(gpu_image, tiles, canvas, view, scene.window);
            samples.push_back(drew ? Ms(t0, Clock::now()) : -1.0);
        }
        const PixelDiff diff = Compare(cpu_image, gpu_image);
        std::printf("%-26s %9.2f %9.2f %9d %9.2f  %s\n", scene.name, cpu_ms, Median(samples), diff.max_channel,
                    diff.mean_channel, CanvasGpuView::WantsGpu(view, canvas) ? "placa" : "de sempre");
    }
    return 0;
}
