// F64b: o canvas como superfície da placa (src/ui/canvas/canvas_gpu_surface.hpp). Na janela de verdade,
// o conteúdo é desenhado direto na textura do widget de OpenGL e as sobreposições ficam na filha de
// cima. O teste compara a tela (superfície + sobreposições) com o caminho de sempre na mesma janela, em
// vários zooms, girada, espelhada, no meio de um traço pela placa e pelo processador, depois de
// redimensionar e de mudar de janela, e confere as voltas ao processador. Sem OpenGL, é pulado.
#include "ignore_desktop_input.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_gpu_surface.hpp"
#include "../src/ui/canvas/canvas_gpu_view.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/gpu/gpu_context.hpp"
#include "../src/ui/gpu/gpu_memory_policy.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "../src/ui/gpu/gpu_surface_setup.hpp"
#include "../src/ui/workspace/user_settings_store.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace Draw;

namespace {

constexpr int kSheet = 1280;   // 5 × 5 ladrilhos
constexpr int kWindowW = 900;
constexpr int kWindowH = 700;
constexpr int kEvents = 10;
constexpr double kBrushPx = 260;
constexpr int kWaitMs = 10000;
constexpr int kSettleMs = 30;
constexpr int kCloseLevels = 6;

void Fill(Layer& layer, int seed, int alpha_low, int alpha_span) {
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            Color32* data = layer.Grid().GetOrCreateTile(tx, ty)->Data();
            for (int i = 0; i < static_cast<int>(Tile::PIXEL_COUNT); ++i) {
                const int gx = tx * Tile::SIZE + i % Tile::SIZE;
                const int gy = ty * Tile::SIZE + i / Tile::SIZE;
                data[i] = Color32(static_cast<uint8_t>(60 + (gx / 5 + seed * 50) % 180),
                                  static_cast<uint8_t>(50 + (gy / 4 + seed * 80) % 190),
                                  static_cast<uint8_t>(40 + ((gx + gy) / 7 + seed * 30) % 200),
                                  static_cast<uint8_t>(alpha_low + (gx / 24 + gy / 16 * seed) % alpha_span));
            }
        }
    }
    layer.BumpRevision();
}

std::shared_ptr<Canvas> MakeDocument(BlendMode above_mode = BlendMode::Multiply) {
    auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 300.0);
    Fill(*canvas->GetLayer(0), 1, 200, 55);
    Fill(*canvas->AddLayer("riscada"), 3, 0, 200);
    Layer* above = canvas->AddLayer("acima").get();
    Fill(*above, 4, 0, 90);
    above->SetBlendMode(above_mode);
    canvas->SetActiveLayerIndex(1);
    return canvas;
}

struct Diff {
    double mean = 0;
    int max = 0;
    double share_over = 0;   // fração de pixels acima de kCloseLevels
};

Diff Compare(const QImage& a, const QImage& b) {
    assert(!a.isNull() && a.size() == b.size());
    Diff diff;
    long long total = 0;
    long long over = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = reinterpret_cast<const QRgb*>(a.constScanLine(y))[x];
            const QRgb q = reinterpret_cast<const QRgb*>(b.constScanLine(y))[x];
            const int delta = std::max({std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)),
                                        std::abs(qBlue(p) - qBlue(q))});
            diff.max = std::max(diff.max, delta);
            total += delta;
            over += delta > kCloseLevels ? 1 : 0;
        }
    }
    const double pixels = static_cast<double>(a.width()) * a.height();
    diff.mean = static_cast<double>(total) / pixels;
    diff.share_over = static_cast<double>(over) / pixels;
    return diff;
}

struct Window {
    BrushEngine engine;
    Renderer renderer;
    DrawTest::IgnoreDesktopInput ignore_desktop_input;   // antes do canvas: vive mais que ele
    CanvasWidget widget;

    explicit Window(std::shared_ptr<Canvas> document) : widget(std::move(document), engine, renderer) {
        widget.resize(kWindowW, kWindowH);
        widget.show();
        widget.SetActiveTool(ToolId::Pen);
        widget.installEventFilter(&ignore_desktop_input);
        engine.SetParams(DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, kBrushPx));
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        assert(WaitForContent());
    }

    [[nodiscard]] bool WaitForContent() {
        return DrawTest::WaitFor([this] { return widget.GpuSurface()->HasContent(); }, kWaitMs);
    }

    void Send(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&widget, &event);
        QApplication::processEvents();
    }

    [[nodiscard]] QWidget& Overlay() const {
        auto* overlay = widget.findChild<QWidget*>(QString::fromLatin1(CanvasGpuSurface::kOverlayName));
        assert(overlay != nullptr);
        return *overlay;
    }

    // Só o que a filha de cima pinta (transparente onde a superfície aparece).
    [[nodiscard]] QImage OverlayImage() const {
        QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        Overlay().render(&image, QPoint(), QRegion(), QWidget::RenderFlags());
        return image;
    }

    // O que a janela mostra: a superfície com as sobreposições por cima.
    [[nodiscard]] QImage Screen() const {
        const QImage overlay = OverlayImage();
        QImage screen = widget.GpuSurface()->GrabContent().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        screen.setDevicePixelRatio(1);
        QPainter(&screen).drawImage(0, 0, overlay);
        return screen.convertToFormat(QImage::Format_RGB32);
    }

    // A mesma tela pelo caminho de sempre: com a vista desligada a filha de cima pinta tudo.
    [[nodiscard]] QImage ProcessorScreen() const {
        const bool stamp = Gpu::Settings::StampEnabled();
        Gpu::Settings::Configure(false, stamp);
        const QImage screen = OverlayImage().convertToFormat(QImage::Format_RGB32);
        Gpu::Settings::Configure(true, stamp);
        return screen;
    }
};

QPointF PointAt(int i) {
    const double t = static_cast<double>(i) / kEvents;
    return QPointF(kWindowW * (0.25 + 0.5 * t), kWindowH * (0.5 + 0.2 * std::sin(t * 5.0)));
}

bool g_all_close = true;

void Expect(const char* name, const Diff& diff, double max_mean, double max_share) {
    const bool close = diff.mean <= max_mean && diff.share_over <= max_share;
    std::cout << "  " << name << ": media " << diff.mean << ", maxima " << diff.max << ", " << diff.share_over * 100
              << "% acima de " << kCloseLevels << (close ? "" : "  <-- LONGE") << "\n";
    g_all_close = g_all_close && close;
}

constexpr double kExactMean = 0.05;       // 100% e ampliação sem filtro: pixel por pixel
constexpr double kExactShare = 0.0001;
constexpr double kFilteredMean = 1.5;     // com filtro: a borda da folha e o arredondamento da placa
constexpr double kFilteredShare = 0.02;
// O traço pela placa arredonda uma vez, o compositor a cada camada: medido até 0,61 de média e 2 de
// máxima (varia com quantos carimbos caem em cada evento). Nenhum pixel pode passar de kCloseLevels.
constexpr double kStrokeMean = 1.0;

void TestViews(Window& w) {
    struct View {
        const char* name;
        float zoom;
        float rotation;
        bool flip;
        float pan;
        bool exact;
    };
    const View views[] = {{"100%", 1, 0, false, 0, true},           {"100% deslocada", 1, 0, false, 37.4F, true},
                          {"100% espelhada", 1, 0, true, 12, true}, {"400%", 4, 0, false, 60, true},
                          {"200%", 2, 0, false, 0, false},          {"100% girada", 1, 20, false, 0, false},
                          {"50%", 0.5F, 0, false, 0, false},        {"45% girada", 0.45F, 33, true, 25, false}};
    for (const View& view : views) {
        w.widget.SetZoom(view.zoom);
        w.widget.SetRotationDegrees(view.rotation);
        w.widget.SetHorizontalFlipped(view.flip);
        w.widget.SetViewportPan(Vec2(view.pan, view.pan / 2));
        w.widget.update();
        QApplication::processEvents();
        const uint64_t readback = Gpu::Settings::CurrentStatus().readback_bytes;
        const QImage screen = w.Screen();
        assert(Gpu::Settings::CurrentStatus().view == Gpu::Backend::OpenGl);
        assert(Gpu::Settings::CurrentStatus().readback_bytes == readback);   // nada volta para a memória
        if (view.zoom < 1) {
            // Reduzida, a placa usa níveis e o processador não: a referência é a vista pela placa que
            // volta para a memória (GpuView já a compara com o processador).
            QImage reference(w.widget.size(), QImage::Format_ARGB32_Premultiplied);
            assert(CanvasGpuView::RenderWithGpu(reference, w.widget.TileCache(), *w.widget.GetCanvas(),
                                                w.widget.GetViewState(), w.widget.size()));
            QPainter(&reference).drawImage(0, 0, w.OverlayImage());
            Expect(view.name, Compare(screen, reference.convertToFormat(QImage::Format_RGB32)), kFilteredMean,
                   kFilteredShare);
            continue;
        }
        Expect(view.name, Compare(screen, w.ProcessorScreen()), view.exact ? kExactMean : kFilteredMean,
               view.exact ? kExactShare : kFilteredShare);
    }
    w.widget.SetHorizontalFlipped(false);
    w.widget.SetRotationDegrees(0);
    w.widget.SetViewportPan(Vec2(0, 0));
    w.widget.SetZoom(1);
    QApplication::processEvents();
    assert(g_all_close);
    std::cout << "Teste 1: a superficie mostra o mesmo que o caminho de sempre, sem leitura de volta. OK\n";
}

// No meio do traço, contra a mesma janela recomposta dos ladrilhos em dia.
void TestStrokes() {
    struct Case {
        const char* name;
        bool stamp_on_gpu;
        float zoom;
        float rotation;
        BlendMode above = BlendMode::Multiply;   // Normal: o outro programa da camada residente
    };
    const Case cases[] = {{"placa, 100%", true, 1, 0},
                          {"placa, 50%", true, 0.5F, 0},
                          {"placa, girada", true, 1, 20},
                          {"placa, 100%, so Normal", true, 1, 0, BlendMode::Normal},
                          {"placa, 50%, so Normal", true, 0.5F, 0, BlendMode::Normal},
                          {"processador, 100%", false, 1, 0},
                          {"processador, 50%", false, 0.5F, 0}};
    for (const Case& c : cases) {
        Gpu::Settings::Configure(true, c.stamp_on_gpu);
        Window w(MakeDocument(c.above));
        w.widget.SetZoom(c.zoom);
        w.widget.SetRotationDegrees(c.rotation);
        QApplication::processEvents();
        const QImage idle = w.Screen();
        w.Send(QEvent::MouseButtonPress, PointAt(0), Qt::LeftButton);
        for (int i = 1; i <= kEvents; ++i) {
            w.Send(QEvent::MouseMove, PointAt(i), Qt::LeftButton);
        }
        const bool resident = CanvasStrokeHandler::ResidentAccelerator(w.widget) != nullptr;
        assert(resident == c.stamp_on_gpu);
        // O que as repinturas do traço (cada uma só no seu trecho) deixaram na superfície.
        const QImage during = w.widget.GpuSurface()->GrabContent().convertToFormat(QImage::Format_RGB32);
        w.engine.FlushAcceleratedPixels();
        w.widget.RecompositeAll();
        QApplication::processEvents();
        const QImage settled = w.widget.GpuSurface()->GrabContent().convertToFormat(QImage::Format_RGB32);
        assert(Compare(idle, during).share_over > 0.01);   // o traço apareceu
        Expect(c.name, Compare(during, settled), kStrokeMean, 0);
        w.Send(QEvent::MouseButtonRelease, PointAt(kEvents), Qt::NoButton);
        DrawTest::PumpEventsFor(kSettleMs);
        const QImage after = w.Screen();
        const QImage reference = c.zoom == 1 ? w.ProcessorScreen() : after;
        Expect("  depois de soltar", Compare(after, reference), kFilteredMean, kFilteredShare);
    }
    Gpu::Settings::Configure(true, false);
    assert(g_all_close);
    std::cout << "Teste 2: o traco aparece na superficie, pela placa e pelo processador. OK\n";
}

void TestFallbacks(Window& w) {
    const auto center_alpha = [&w] { return qAlpha(w.OverlayImage().pixel(kWindowW / 2 + 90, kWindowH / 2 + 90)); };
    assert(center_alpha() == 0);   // a filha de cima deixa ver a superfície
    w.widget.SetGrayscaleView(true);
    QApplication::processEvents();
    assert(center_alpha() == Gpu::kOpaqueAlpha && !w.widget.GpuSurface()->HasContent());
    w.widget.SetGrayscaleView(false);
    QApplication::processEvents();
    assert(center_alpha() == 0 && w.widget.GpuSurface()->HasContent());
    // Sem memória de vídeo para a vista: o processador assume, e a placa volta quando couber.
    Gpu::Context::Shared()->LimitMemoryForTest(Gpu::kBytesPerMegabyte);
    w.widget.RecompositeAll();
    QApplication::processEvents();
    assert(center_alpha() == Gpu::kOpaqueAlpha);
    Gpu::Context::Shared()->LimitMemoryForTest(0);
    w.widget.update(QRect(0, 0, 20, 20));   // só um canto: o resto tem de ser descoberto também
    DrawTest::PumpEventsFor(kSettleMs);
    assert(w.widget.GpuSurface()->HasContent() && center_alpha() == 0);
    Expect("de volta a placa", Compare(w.Screen(), w.ProcessorScreen()), kExactMean, kExactShare);
    assert(g_all_close);
    std::cout << "Teste 3: preto e branco e falta de memoria caem no processador e voltam. OK\n";
}

void TestWindowChanges(Window& w) {
    // O mouse e a caneta são do canvas, não das filhas que o cobrem.
    assert(w.widget.childAt(kWindowW / 2, kWindowH / 2) == nullptr);
    w.widget.resize(kWindowW - 217, kWindowH - 95);
    DrawTest::PumpEventsFor(kSettleMs);
    assert(w.WaitForContent());
    Expect("redimensionada", Compare(w.Screen(), w.ProcessorScreen()), kExactMean, kExactShare);
    // Canvas flutuante: a mesma janela de pintura muda de dono, e o contexto dela renasce.
    {
        QWidget other;
        other.resize(kWindowW, kWindowH);
        auto* layout = new QHBoxLayout(&other);
        layout->addWidget(&w.widget);
        other.show();
        DrawTest::PumpEventsFor(kSettleMs);
        assert(w.WaitForContent());
        Expect("em outra janela", Compare(w.Screen(), w.ProcessorScreen()), kExactMean, kExactShare);
        w.widget.setParent(nullptr);
    }
    w.widget.show();
    DrawTest::PumpEventsFor(kSettleMs);
    assert(w.WaitForContent());
    Expect("de volta", Compare(w.Screen(), w.ProcessorScreen()), kExactMean, kExactShare);
    assert(g_all_close);
    std::cout << "Teste 4: redimensionar e trocar de janela redesenham a superficie. OK\n";
}

// A preferência é lida do arquivo antes de o QApplication existir, na mesma pasta que ele usará.
void PrepareFromStoredPreference(int argc, char** argv) {
#ifdef Q_OS_WIN
    Q_UNUSED(argc);   // a pasta de dados do Windows não se isola por variável de ambiente
    Q_UNUSED(argv);
    Gpu::RequestSharedContexts();
#else
    static QTemporaryDir data;
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    qunsetenv(Gpu::kViewEnvironmentVariable);
    Gpu::PrepareSurfaceBeforeApplication(argc, argv);
    assert(!QCoreApplication::testAttribute(Qt::AA_ShareOpenGLContexts));   // sem preferência: nada muda

    const QDir folder(data.filePath(QFileInfo(QString::fromLocal8Bit(argv[0])).fileName()));
    assert(folder.mkpath("."));
    UserSettings settings;
    settings.display.gpu_view = true;
    assert(UserSettingsIO::Save(folder.filePath(kUserSettingsFileName).toStdString(), settings));
    Gpu::PrepareSurfaceBeforeApplication(argc, argv);
    assert(QCoreApplication::testAttribute(Qt::AA_ShareOpenGLContexts));
    std::cout << "Teste 0: a preferencia gravada vale antes do QApplication. OK\n";
#endif
}

} // namespace

int main(int argc, char** argv) {
    PrepareFromStoredPreference(argc, argv);
    QApplication app(argc, argv);
#ifndef Q_OS_WIN
    assert(QFile::exists(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                             .filePath(kUserSettingsFileName)));   // a mesma pasta, vista pelo programa
#endif
    Gpu::Settings::Configure(true, false);
    if (!CanvasGpuSurface::Available() || !Gpu::Context::Shared()->MakeCurrent()) {
        std::cout << "GpuSurface: sem OpenGL nesta maquina, pulado\n";
        return 0;
    }
    Gpu::Context::Shared()->DoneCurrent();
    {
        Window window(MakeDocument());
        TestViews(window);
        TestFallbacks(window);
        TestWindowChanges(window);
    }
    TestStrokes();
    std::cout << "GpuSurface: OK\n";
    return 0;
}
