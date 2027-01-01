// docs/GPU.md §3.1, camada residente: durante um traço acelerado a camada riscada fica só na placa
// e a tela mostra a região riscada a partir dela. O teste risca o mesmo traço duas vezes na janela
// de verdade — tudo pelo processador e com a camada residente — num documento de quatro camadas
// (uma de multiplicar abaixo, duas normais acima) e compara a TELA a cada evento, por tolerância.
// Também confere que o traço cai fora do modo residente quando a pilha não deixa, e que depois de
// soltar a caneta a tela e o documento estão em dia. Sem OpenGL, as comparações são puladas.
#include "ignore_desktop_input.hpp"
#include "../src/brush/brush_engine.hpp"
#include "../src/render/layer_sandwich.hpp"
#include "../src/render/renderer.hpp"
#include "../src/ui/canvas/canvas_stroke_handler.hpp"
#include "../src/ui/canvas/canvas_gpu_view.hpp"
#include "../src/ui/canvas/canvas_widget.hpp"
#include "../src/ui/gpu/gpu_context.hpp"
#include "../src/ui/gpu/gpu_memory_policy.hpp"
#include "../src/ui/gpu/gpu_status.hpp"
#include "event_wait.hpp"
#include "heavy_stroke_scene.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QWindow>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr int kSheet = 1280;   // 5 × 5 ladrilhos
constexpr int kWindowW = 900;
constexpr int kWindowH = 700;
constexpr int kEvents = 10;
constexpr double kBrushPx = 260;
constexpr int kExposeWaitMs = 10000;
constexpr int kExposeSliceMs = 10;
// Medido em 2026-12-21 (RX 9070 XT), durante o traço: 100% média 0,66 e máxima 2; 50% média 0,38
// e máxima 3; 200% média 1,0 e máxima 15, com 0,11% dos pixels acima de 6 níveis.
// Em 100% sem giro a diferença é só arredondamento (o compositor arredonda a cada camada; a placa,
// uma vez). Com escala ou giro soma-se a ordem das contas: o processador compõe as camadas e
// depois filtra a imagem pronta; a placa filtra cada parte e depois compõe, o que difere nas
// bordas duras de transparência (o documento do teste é cheio delas, de propósito).
// Os tetos pegam erro de verdade: camada fora do lugar, ordem trocada, papel errado, ladrilho que
// não apareceu.
constexpr double kMaxExactMeanDiff = 1.0;
constexpr int kMaxExactViewDiff = 6;            // 100% sem giro: um pixel da folha por pixel da tela
constexpr double kMaxFilteredMeanDiff = 2.0;
constexpr double kMaxFilteredOutliers = 0.01;   // fração de pixels acima de kMaxExactViewDiff

// As vistas são todas medidas antes de o teste decidir: a saída mostra as quatro.
bool g_all_close = true;

void Fill(Layer& layer, int seed, int alpha_low, int alpha_span) {
    for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
        for (int tx = 0; tx * Tile::SIZE < kSheet; ++tx) {
            Color32* data = layer.Grid().GetOrCreateTile(tx, ty)->Data();
            for (int y = 0; y < Tile::SIZE; ++y) {
                for (int x = 0; x < Tile::SIZE; ++x) {
                    const int gx = tx * Tile::SIZE + x;
                    const int gy = ty * Tile::SIZE + y;
                    const int alpha = alpha_span == 0 ? alpha_low : alpha_low + ((gx / 24 + gy / 16 * seed) % alpha_span);
                    data[y * Tile::SIZE + x] =
                        Color32(static_cast<uint8_t>(60 + (gx / 5 + seed * 50) % 180),
                                static_cast<uint8_t>(50 + (gy / 4 + seed * 80) % 190),
                                static_cast<uint8_t>(40 + ((gx + gy) / 7 + seed * 30) % 200), static_cast<uint8_t>(alpha));
                }
            }
        }
    }
    layer.BumpRevision();
}

// Fundo opaco, uma de multiplicar, a camada riscada (80% de opacidade) e duas normais por cima.
// `above_mode`: o modo da primeira camada de cima (Normal deixa o traço residente).
std::shared_ptr<Canvas> MakeDocument(BlendMode above_mode) {
    auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 300.0);
    Fill(*canvas->GetLayer(0), 1, 255, 0);
    Layer* multiply = canvas->AddLayer("multiplicar").get();
    Fill(*multiply, 2, 40, 120);
    multiply->SetBlendMode(BlendMode::Multiply);
    Layer* painted = canvas->AddLayer("riscada").get();
    Fill(*painted, 3, 0, 200);
    painted->SetOpacity(0.8f);
    Layer* above = canvas->AddLayer("acima").get();
    Fill(*above, 4, 0, 90);
    above->SetBlendMode(above_mode);
    Layer* top = canvas->AddLayer("topo").get();
    Fill(*top, 5, 0, 40);
    top->SetOpacity(0.7f);
    canvas->SetActiveLayerIndex(2);
    return canvas;
}

struct StrokeView {
    std::shared_ptr<Canvas> canvas;
    BrushEngine engine;
    Renderer renderer;
    DrawTest::IgnoreDesktopInput ignore_desktop_input;   // antes do canvas: vive mais que ele
    CanvasWidget widget;

    StrokeView(std::shared_ptr<Canvas> document, float zoom, float rotation_deg)
        : canvas(std::move(document)), widget(canvas, engine, renderer) {
        widget.resize(kWindowW, kWindowH);
        widget.show();
        for (int waited = 0;
             waited < kExposeWaitMs && !(widget.windowHandle() && widget.windowHandle()->isExposed());
             waited += kExposeSliceMs) {
            DrawTest::PumpEventsFor(kExposeSliceMs);
        }
        widget.SetActiveTool(ToolId::Pen);
        widget.installEventFilter(&ignore_desktop_input);
        engine.SetParams(DrawTest::HeavyStroke::PresetAt(DrawTest::HeavyStroke::kOilRealId, kBrushPx));
        engine.SetStabilizerLevel(0);
        engine.SetActiveColor(Color32(230, 40, 40, 255));
        widget.SetZoom(zoom);
        widget.SetRotationDegrees(rotation_deg);
        widget.SetViewportPan(Vec2());   // girar segue o ponteiro, e aqui ele é o mouse da pessoa
        widget.RecompositeAll();
        QApplication::processEvents();
    }

    void Send(QEvent::Type type, QPointF pos, Qt::MouseButtons buttons) {
        QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
        QApplication::sendEvent(&widget, &event);
        QApplication::processEvents();
    }

    [[nodiscard]] QImage Screen() { return widget.grab().toImage().convertToFormat(QImage::Format_RGB32); }
};

QPointF PointAt(int i) {
    const double t = static_cast<double>(i) / kEvents;
    return QPointF(kWindowW * (0.25 + 0.5 * t), kWindowH * (0.5 + 0.2 * std::sin(t * 5.0)));
}

struct Diff {
    double mean = 0;
    int max = 0;
    double share_over = 0;   // fração de pixels acima de kMaxExactViewDiff
};

Diff Compare(const QImage& a, const QImage& b) {
    assert(a.size() == b.size());
    Diff diff;
    long long total = 0;
    long long over = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* row_a = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* row_b = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const int delta = std::max({std::abs(qRed(row_a[x]) - qRed(row_b[x])),
                                        std::abs(qGreen(row_a[x]) - qGreen(row_b[x])),
                                        std::abs(qBlue(row_a[x]) - qBlue(row_b[x]))});
            diff.max = std::max(diff.max, delta);
            total += delta;
            over += delta > kMaxExactViewDiff ? 1 : 0;
        }
    }
    const double pixels = static_cast<double>(a.width()) * a.height();
    diff.mean = static_cast<double>(total) / pixels;
    diff.share_over = static_cast<double>(over) / pixels;
    return diff;
}

struct Run {
    std::vector<QImage> during;   // a tela depois de cada evento do traço
    QImage after;                 // a tela depois de soltar
    bool accelerated = false;
    bool resident = false;
    bool deferred = false;
};

Run Paint(bool with_gpu, const std::shared_ptr<Canvas>& document, float zoom, float rotation_deg) {
    Gpu::Settings::Configure(false, with_gpu);
    StrokeView view(document, zoom, rotation_deg);
    Run run;
    view.Send(QEvent::MouseButtonPress, PointAt(0), Qt::LeftButton);
    for (int i = 1; i <= kEvents; ++i) {
        view.Send(QEvent::MouseMove, PointAt(i), Qt::LeftButton);
        run.accelerated = view.engine.IsStrokeAccelerated();
        run.resident = CanvasStrokeHandler::ResidentAccelerator(view.widget) != nullptr;
        run.deferred = view.engine.TilesDeferred();
        assert(run.resident == run.deferred);
        run.during.push_back(view.Screen());
    }
    view.Send(QEvent::MouseButtonRelease, PointAt(kEvents), Qt::NoButton);
    assert(!view.engine.IsInStroke());
    assert(!view.engine.TilesDeferred());
    assert(CanvasStrokeHandler::ResidentAccelerator(view.widget) == nullptr);
    run.after = view.Screen();
    Gpu::Settings::Configure(false, false);
    return run;
}

// Tela a cada evento, e depois de soltar, com a camada residente contra o processador.
bool CheckView(const char* name, float zoom, float rotation_deg) {
    const Run cpu = Paint(false, MakeDocument(BlendMode::Normal), zoom, rotation_deg);
    const Run gpu = Paint(true, MakeDocument(BlendMode::Normal), zoom, rotation_deg);
    assert(!cpu.accelerated && !cpu.resident && !cpu.deferred);
    if (!gpu.accelerated) {
        std::cout << "  " << name << ": a placa recusou o traco (sem OpenGL?): comparacao pulada\n";
        return false;
    }
    assert(gpu.resident && gpu.deferred);
    const bool exact_view = zoom == 1.0f && rotation_deg == 0.0f;
    Diff worst;
    for (size_t i = 0; i < cpu.during.size(); ++i) {
        assert(cpu.during[i] != cpu.during.front() || i == 0);   // o traço anda: a tela muda a cada evento
        const Diff diff = Compare(cpu.during[i], gpu.during[i]);
        worst.mean = std::max(worst.mean, diff.mean);
        worst.max = std::max(worst.max, diff.max);
        worst.share_over = std::max(worst.share_over, diff.share_over);
    }
    const Diff after = Compare(cpu.after, gpu.after);
    std::cout << "  " << name << ": durante o traco, media " << worst.mean << ", maxima " << worst.max << ", "
              << worst.share_over * 100 << "% acima de " << kMaxExactViewDiff << " niveis; depois de soltar, media "
              << after.mean << ", maxima " << after.max << "\n";
    const bool close = exact_view ? (worst.mean < kMaxExactMeanDiff && worst.max <= kMaxExactViewDiff)
                                  : (worst.mean < kMaxFilteredMeanDiff && worst.share_over <= kMaxFilteredOutliers);
    // Depois de soltar, as duas telas são do compositor de sempre: só o carimbo da placa as separa.
    g_all_close = g_all_close && close && after.mean < kMaxExactMeanDiff && after.max <= kMaxExactViewDiff;
    return true;
}

} // namespace

// A pincelada em segundo plano pinta pelo processador e não fala com a placa. Com as duas opções
// ligadas, o traço que a placa aceita é pintado por ela, no motor da janela, e não pelo trabalhador.
void TestGpuGoesBeforeWorker() {
    StrokeView view(MakeDocument(BlendMode::Normal), 1.0f, 0.0f);
    InputSettings input = view.widget.GetInputSettings();
    input.stroke_worker = true;
    view.widget.SetInputSettings(input);
    Gpu::Settings::SetStampEnabled(true);
    view.Send(QEvent::MouseButtonPress, PointAt(0), Qt::LeftButton);
    view.Send(QEvent::MouseMove, PointAt(1), Qt::LeftButton);
    const bool by_engine = view.engine.IsInStroke();   // com o trabalhador, o motor da janela nem começa
    const bool by_gpu = view.engine.IsStrokeAccelerated();
    view.Send(QEvent::MouseButtonRelease, PointAt(1), Qt::NoButton);
    Gpu::Settings::SetStampEnabled(false);
    assert(by_engine && by_gpu);
    std::cout << "Teste 3: o traco que a placa aceita nao vai para a pincelada em segundo plano. OK\n";
}

// Placa ligada, trabalhador ligado, mas a placa recusa já no começo (folha acima do limite de
// textura/teto de memória): o traço segue pelo motor do processador na janela, não pelo trabalhador.
void TestGpuRefusesWithWorkerOn() {
    constexpr int kHugeSheet = 50000;   // só ocupa memória de vídeo se a placa tentar a camada inteira
    StrokeView view(std::make_shared<Canvas>(kHugeSheet, kHugeSheet, 300.0), 1.0f, 0.0f);
    InputSettings input = view.widget.GetInputSettings();
    input.stroke_worker = true;
    view.widget.SetInputSettings(input);
    Gpu::Settings::SetStampEnabled(true);
    view.Send(QEvent::MouseButtonPress, PointAt(0), Qt::LeftButton);
    const bool by_engine = view.engine.IsInStroke();
    const bool accelerated = view.engine.IsStrokeAccelerated();
    const bool by_worker = CanvasStrokeHandler::WorkerStrokePending(view.widget);
    view.Send(QEvent::MouseMove, PointAt(1), Qt::LeftButton);
    view.Send(QEvent::MouseButtonRelease, PointAt(1), Qt::NoButton);
    const QString reason = Gpu::Settings::CurrentStatus().stamp_reason;
    Gpu::Settings::SetStampEnabled(false);
    assert(by_engine && !accelerated && !by_worker);
    assert(!reason.isEmpty());
    std::cout << "Teste 4: placa que recusa na hora com o segundo plano ligado cai no processador na janela. OK\n";
}

// Vista afastada pela placa: riscar não pode mudar o filtro do que já estava na tela. Compara a tela
// no meio do traço com a de depois de soltar, no mesmo documento: são o mesmo desenho, um saído da
// camada residente e o outro da vista parada. Com linhas de 1 px, trocar de filtro salta aos olhos.
void TestThinLinesKeepTheirFilter() {
    constexpr int kLineStep = 9;
    // O que sobra acima de kMaxExactViewDiff é o contorno de 1 px da folha, que o trecho riscado cobre
    // até soltar (medido: 0,13% dos pixels, máxima 29).
    constexpr double kMaxMean = 0.5;
    constexpr double kMaxOutline = 0.004;
    for (const float rotation_deg : {0.0f, 20.0f}) {
        const std::shared_ptr<Canvas> canvas = MakeDocument(BlendMode::Normal);
        Layer& lines = *canvas->GetLayer(4);
        for (int y = 0; y < kSheet; ++y) {
            for (int x = (y / 3) % kLineStep; x < kSheet; x += kLineStep) {
                lines.Grid().GetOrCreateTile(x / Tile::SIZE, y / Tile::SIZE)
                    ->Data()[(y % Tile::SIZE) * Tile::SIZE + x % Tile::SIZE] = Color32(10, 10, 20, 255);
            }
        }
        lines.BumpRevision();
        Gpu::Settings::Configure(true, true);
        StrokeView view(canvas, 0.3f, rotation_deg);
        view.Send(QEvent::MouseButtonPress, PointAt(0), Qt::LeftButton);
        for (int i = 1; i <= kEvents; ++i) {
            view.Send(QEvent::MouseMove, PointAt(i), Qt::LeftButton);
        }
        const bool resident = CanvasStrokeHandler::ResidentAccelerator(view.widget) != nullptr;
        const bool view_on_gpu = Gpu::Settings::CurrentStatus().view == Gpu::Backend::OpenGl;
        const QImage during = view.Screen();
        view.Send(QEvent::MouseButtonRelease, PointAt(kEvents), Qt::NoButton);
        const Diff diff = Compare(during, view.Screen());
        Gpu::Settings::Configure(false, false);
        std::cout << "  linhas finas a 30%, giro " << rotation_deg << ": do traco para o solto, media " << diff.mean
                  << ", maxima " << diff.max << ", " << diff.share_over * 100 << "% acima de " << kMaxExactViewDiff
                  << "\n";
        assert(resident && view_on_gpu);
        assert(diff.mean < kMaxMean && diff.share_over <= kMaxOutline);
    }
    std::cout << "Teste 5: riscar com a vista afastada nao muda o filtro da tela. OK\n";
}

// Riscar em cima da borda da folha não pode apagar o contorno dela, com a vista de cada lado e o
// papel aparecendo (é por baixo das camadas que o caminho do processador o desenha). Compara o meio
// do traço com a tela de depois de soltar, só na faixa em volta da borda.
void TestSheetOutlineStays() {
    constexpr int kBandPx = 2;
    // Medido sem o contorno: média de 7 a 28 níveis na faixa; com ele, de 0,3 a 1,6.
    constexpr double kMaxBandMean = 3;
    double worst = 0;
    struct Case { bool view_on_gpu; float zoom; float rotation_deg; };
    for (const Case& c : {Case{false, 1.0f, 0.0f}, Case{false, 2.0f, 0.0f}, Case{false, 1.0f, 20.0f},
                          Case{true, 0.5f, 0.0f}, Case{true, 1.0f, 20.0f}}) {
        const auto canvas = std::make_shared<Canvas>(kSheet, kSheet, 300.0);
        Gpu::Settings::Configure(c.view_on_gpu, true);
        StrokeView view(canvas, c.zoom, c.rotation_deg);
        // A borda esquerda da folha no centro da janela; o traço corre ao longo dela.
        const QPointF center(kWindowW / 2.0, kWindowH / 2.0);
        const auto on_window = [&](double sheet_y) {
            return CanvasGpuView::SheetToWindow(view.widget.GetViewState(), *canvas, QSize(kWindowW, kWindowH))
                .map(QPointF(0, sheet_y));
        };
        view.widget.SetPan(0, kSheet / 2.0f);   // o ponto da folha que fica no centro da janela
        QApplication::processEvents();
        const QPointF along = (on_window(kSheet / 2.0 + 1) - on_window(kSheet / 2.0)) / c.zoom;   // 1 px da janela
        const auto at = [&](double t) { return center + along * t; };
        const QImage idle = view.Screen();
        view.Send(QEvent::MouseButtonPress, at(-60), Qt::LeftButton);
        for (int i = 1; i <= kEvents; ++i) {
            view.Send(QEvent::MouseMove, at(-60 + 120.0 * i / kEvents), Qt::LeftButton);
        }
        const bool resident = CanvasStrokeHandler::ResidentAccelerator(view.widget) != nullptr;
        const bool view_active = Gpu::Settings::CurrentStatus().view == Gpu::Backend::OpenGl;
        const QImage during = view.Screen();
        view.Send(QEvent::MouseButtonRelease, at(60), Qt::NoButton);
        const QImage after = view.Screen();
        Gpu::Settings::Configure(false, false);
        double total = 0;
        int count = 0;
        const QPointF across(-along.y(), along.x());
        for (int t = -60; t <= 60; ++t) {
            for (int side = -kBandPx; side <= kBandPx; ++side) {
                const QPoint p = (at(t) + across * side).toPoint();
                total += std::abs(qGray(during.pixel(p)) - qGray(after.pixel(p)));
                ++count;
            }
        }
        std::cout << "  contorno, vista " << (c.view_on_gpu ? "placa" : "processador") << ", " << c.zoom * 100
                  << "%, giro " << c.rotation_deg << ": media na borda " << total / count << std::endl;
        assert((on_window(kSheet / 2.0) - center).manhattanLength() < 1);
        assert(resident && view_active == c.view_on_gpu);
        assert(during != idle);
        worst = std::max(worst, total / count);
    }
    assert(worst < kMaxBandMean);
    std::cout << "Teste 6: o contorno da folha continua na tela durante o traco. OK\n";
}

// Máscara, recorte, cor de camada e modos de mesclagem na camada riscada e acima dela: a placa faz a
// conta do compositor. Compara a tela no meio do traço (camada na placa) com a mesma janela depois de
// devolver os pixels aos ladrilhos e recompor (o compositor de sempre), sem soltar a caneta nem abrir
// outra janela: os dois encerram o traço, e o fim dele ainda carimba a ponta.
void TestStacksWithBlending() {
    constexpr int kModes = static_cast<int>(kLastBlendMode) + 1;
    constexpr int kAboveShift = 5;    // o modo de cima anda junto com o da camada, sem repetir o par
    // Medido (RX 9070 XT): sem escala, média até 0,43 e máxima 2 (Cor e Matiz arredondam em outro
    // ponto). Com escala soma-se o filtro da janela; girada, a borda da folha.
    constexpr double kMaxMean = 0.6;
    constexpr int kMaxLevel = 3;
    constexpr double kMaxScaledMean = 1.0;
    constexpr double kMaxScaledOutliers = 0.003;
    struct Case {
        std::string name;
        std::shared_ptr<Canvas> document;
        float zoom = 1.0f;
        float rotation_deg = 0.0f;
        bool view_on_gpu = false;
    };
    std::vector<Case> cases;
    for (int i = 0; i < kModes; ++i) {
        Case c{"modo " + std::to_string(i), MakeDocument(static_cast<BlendMode>((i + kAboveShift) % kModes))};
        c.document->GetLayer(2)->SetBlendMode(static_cast<BlendMode>(i));
        cases.push_back(c);
    }
    const auto hide_stripes = [](Layer& layer) {
        layer.EnableMask(true);
        for (int ty = 0; ty * Tile::SIZE < kSheet; ++ty) {
            for (int tx = 0; tx * Tile::SIZE < kSheet; tx += 2) {   // ladrilho sem máscara mostra tudo
                Color32* data = layer.MaskGrid().GetOrCreateTile(tx, ty)->Data();
                for (size_t p = 0; p < Tile::PIXEL_COUNT; ++p) {
                    data[p] = Color32(0, 0, 0, static_cast<uint8_t>((p / 20) % 256));
                }
            }
        }
    };
    const auto everything = [&]() {
        const std::shared_ptr<Canvas> document = MakeDocument(BlendMode::Multiply);
        Layer& painted = *document->GetLayer(2);
        hide_stripes(painted);
        painted.SetClippingGroup(true);
        painted.SetBlendMode(BlendMode::Screen);
        painted.SetLayerColorEnabled(true);
        painted.SetLayerColor(Color32(20, 60, 200, 255));
        painted.SetSubColor(Color32(250, 240, 200, 255));
        return document;
    };
    Case mask{"mascara", MakeDocument(BlendMode::Normal)};
    hide_stripes(*mask.document->GetLayer(2));
    cases.push_back(mask);
    Case clip{"recortada pela de baixo", MakeDocument(BlendMode::Normal)};
    clip.document->GetLayer(2)->SetClippingGroup(true);
    cases.push_back(clip);
    Case clipped_above{"recortada por ela, multiplicar", MakeDocument(BlendMode::Multiply)};
    clipped_above.document->GetLayer(3)->SetClippingGroup(true);
    clipped_above.document->GetLayer(4)->SetClippingGroup(true);
    cases.push_back(clipped_above);
    // Conjunto de recorte com a camada riscada no meio dele, sobre base translúcida com modo próprio.
    Case middle_of_group{"no meio do conjunto de recorte", MakeDocument(BlendMode::Multiply)};
    for (const size_t i : {size_t{2}, size_t{3}}) {
        middle_of_group.document->GetLayer(i)->SetClippingGroup(true);
    }
    middle_of_group.document->GetLayer(1)->SetOpacity(0.6f);
    middle_of_group.document->GetLayer(1)->SetBlendMode(BlendMode::Overlay);
    cases.push_back(middle_of_group);
    Case group_on_folder{"recortada por pasta", MakeDocument(BlendMode::Screen)};
    const auto folder_layer = std::make_shared<Layer>("pasta", LayerType::Folder);
    Layer& folder = *folder_layer;
    folder.SetId(group_on_folder.document->NextLayerId());
    group_on_folder.document->GetLayer(1)->SetParentFolderId(folder.Id());
    group_on_folder.document->InsertLayer(2, folder_layer);
    folder.SetIsolated(true);
    folder.SetOpacity(0.7f);
    group_on_folder.document->GetLayer(3)->SetClippingGroup(true);
    group_on_folder.document->SetActiveLayerIndex(3);
    cases.push_back(group_on_folder);
    // A pasta que serve de base tem outro recorte dentro: ela entra inteira (sumia o que havia embaixo dele).
    Case clip_inside{"recortada por pasta com recorte dentro", MakeDocument(BlendMode::Normal)};
    const auto base_folder = std::make_shared<Layer>("pasta", LayerType::Folder);
    base_folder->SetId(clip_inside.document->NextLayerId());
    const auto inner = std::make_shared<Layer>("recorte de dentro", LayerType::Raster);
    clip_inside.document->InsertLayer(2, base_folder);
    inner->SetId(clip_inside.document->NextLayerId());
    clip_inside.document->InsertLayer(2, inner);
    Fill(*inner, 6, 0, 120);
    inner->SetClippingGroup(true);
    for (const size_t i : {size_t{0}, size_t{1}, size_t{2}}) {
        clip_inside.document->GetLayer(i)->SetParentFolderId(base_folder->Id());
    }
    clip_inside.document->GetLayer(4)->SetClippingGroup(true);
    clip_inside.document->SetActiveLayerIndex(4);
    cases.push_back(clip_inside);
    cases.push_back({"tudo junto", everything()});
    cases.push_back({"tudo junto, 50%", everything(), 0.5f});
    cases.push_back({"tudo junto, 200%", everything(), 2.0f});
    cases.push_back({"tudo junto, girada", everything(), 1.0f, 20.0f});
    cases.push_back({"tudo junto, 50%, vista pela placa", everything(), 0.5f, 0.0f, true});

    bool all_close = true;
    for (const Case& c : cases) {
        Gpu::Settings::Configure(c.view_on_gpu, true);
        StrokeView view(c.document, c.zoom, c.rotation_deg);
        const QImage idle = view.Screen();
        view.Send(QEvent::MouseButtonPress, PointAt(0), Qt::LeftButton);
        for (int i = 1; i <= kEvents; i += 3) {
            view.Send(QEvent::MouseMove, PointAt(i), Qt::LeftButton);
        }
        const bool resident = CanvasStrokeHandler::ResidentAccelerator(view.widget) != nullptr;
        const QImage during = view.Screen();
        view.engine.FlushAcceleratedPixels();   // nada à frente na placa: a tela sai só dos ladrilhos
        view.widget.RecompositeAll();
        const Diff diff = Compare(during, view.Screen());
        view.Send(QEvent::MouseButtonRelease, PointAt(kEvents), Qt::NoButton);
        Gpu::Settings::Configure(false, false);
        const bool scaled = c.zoom != 1.0f || c.rotation_deg != 0.0f;
        const bool close = scaled ? (diff.mean < kMaxScaledMean && diff.share_over <= kMaxScaledOutliers)
                                  : (diff.mean < kMaxMean && diff.max <= kMaxLevel);
        std::cout << "  " << c.name << ": media " << diff.mean << ", maxima " << diff.max << ", "
                  << diff.share_over * 100 << "% acima de " << kMaxExactViewDiff << (resident ? "" : " (NAO residente)")
                  << (close ? "" : "  <-- LONGE") << (during == idle ? "  <-- PARADA" : "") << "\n";
        all_close = all_close && close && resident && during != idle;
    }
    assert(all_close);
    std::cout << "Teste 7: mascara, recorte, cor e modos de mesclagem aparecem certos durante o traco. OK\n";

    // Placa em que a camada cabe, mas não as texturas da pilha para a folha inteira: o traço continua
    // na placa, só que devolvendo os pixels a cada passo.
    // Medido: a camada, a cópia de trecho e a vista seguram 20 MB; os seis passos na folha inteira pedem
    // mais 45. (A vista segurava mais: o teto era 70 até ela enviar ladrilhos reduzidos.)
    constexpr uint64_t kTightBudget = 55 * Gpu::kBytesPerMegabyte;
    const auto many_steps = [&]() {
        const std::shared_ptr<Canvas> document = everything();
        while (ResolveLayerSandwich(*document, *document->GetLayer(2)).above.size() < kMaxSandwichSteps) {
            document->AddLayer("mais")->SetBlendMode(BlendMode::Multiply);
        }
        document->SetActiveLayerIndex(2);
        return document;
    };
    assert(Paint(true, many_steps(), 1.0f, 0.0f).resident);
    Gpu::Context::Shared()->LimitMemoryForTest(kTightBudget);
    const Run tight = Paint(true, many_steps(), 1.0f, 0.0f);
    Gpu::Context::Shared()->LimitMemoryForTest(0);
    assert(tight.accelerated && !tight.resident);
    std::cout << "Teste 8: sem memoria para a pilha o traco sai do modo residente. OK\n";
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    // O teste compara o processador com a placa: com a placa forçada pelo ambiente não há o que comparar.
    if (qEnvironmentVariableIntValue(Gpu::kStampEnvironmentVariable) != 0 ||
        qEnvironmentVariableIntValue(Gpu::kViewEnvironmentVariable) != 0) {
        std::cout << "GpuResidentUi: pulado (placa forcada pelo ambiente)\n";
        return 0;
    }
    if (CheckView("100%", 1.0f, 0.0f)) {
        CheckView("50%", 0.5f, 0.0f);
        CheckView("200%", 2.0f, 0.0f);
        CheckView("100% girada 20 graus", 1.0f, 20.0f);
        assert(g_all_close);
        std::cout << "Teste 1: a tela com a camada na placa acompanha a do processador em 4 vistas. OK\n";

        // Contorno na camada riscada: a pilha não se separa, o traço vai pela placa mas os
        // ladrilhos voltam a cada passo, e a tela continua certa.
        const auto outlined = []() {
            const std::shared_ptr<Canvas> document = MakeDocument(BlendMode::Normal);
            BorderEffect border;
            border.SetEnabled(true);
            document->GetLayer(2)->SetBorder(border);
            return document;
        };
        const Run cpu = Paint(false, outlined(), 1.0f, 0.0f);
        const Run gpu = Paint(true, outlined(), 1.0f, 0.0f);
        assert(gpu.accelerated && !gpu.resident && !gpu.deferred);
        Diff worst;
        for (size_t i = 0; i < cpu.during.size(); ++i) {
            const Diff diff = Compare(cpu.during[i], gpu.during[i]);
            worst.mean = std::max(worst.mean, diff.mean);
            worst.max = std::max(worst.max, diff.max);
        }
        std::cout << "  fora do modo residente: media " << worst.mean << ", maxima " << worst.max << "\n";
        assert(worst.mean < kMaxExactMeanDiff && worst.max <= kMaxExactViewDiff);
        std::cout << "Teste 2: com contorno na camada o traco sai do modo residente e a tela segue certa. OK\n";
        TestGpuGoesBeforeWorker();
        TestGpuRefusesWithWorkerOn();
        TestThinLinesKeepTheirFilter();
        TestSheetOutlineStays();
        TestStacksWithBlending();
    }
    std::cout << "GpuResidentUi: OK\n";
    return 0;
}
