#include "../src/ui/canvas/canvas_busy_overlay.hpp"
#include "../src/filters/filter_runner.hpp"
#include "../src/core/canvas/canvas.hpp"
#include "../src/core/layers/layer.hpp"
#include <QApplication>
#include <QWidget>
#include <QFontMetrics>
#include <QThreadPool>
#include <iostream>
#include <cassert>
#include <chrono>

using namespace Draw;

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    std::cout << "=== Teste Unitário: CanvasBusyOverlay ===" << std::endl;

    QWidget parent;
    parent.resize(800, 600);
    parent.show();

    CanvasBusyOverlay overlay(&parent);

    // Teste 1: Estado inicial
    assert(!overlay.IsBusy());
    assert(overlay.isHidden());
    std::cout << "[Teste 1] Estado inicial limpo e oculto: SUCESSO!" << std::endl;

    // Teste 2: Exibição padrão
    overlay.ShowBusy("Aplicando...");
    assert(overlay.IsBusy());
    assert(overlay.Text() == "Aplicando...");
    assert(!overlay.isHidden());
    assert(overlay.isVisible());
    std::cout << "[Teste 2] ShowBusy ativado com texto correto: SUCESSO!" << std::endl;

    // Teste 3: Posicionamento no canto superior direito
    overlay.UpdatePosition(800, 600);
    assert(overlay.x() == (800 - overlay.width() - 16));
    assert(overlay.y() == 16);
    std::cout << "[Teste 3] Posicionamento no canto superior direito (x=" << overlay.x() 
              << ", y=" << overlay.y() << "): SUCESSO!" << std::endl;

    // Teste 4: Atualização de texto dinâmico
    overlay.ShowBusy("Processando Blur...");
    assert(overlay.Text() == "Processando Blur...");
    std::cout << "[Teste 4] Texto dinâmico atualizado: SUCESSO!" << std::endl;

    // Teste 4b: notificacao de autosave e longa, a capsula precisa crescer para nao corta-la
    overlay.ShowBusy("Salvando automaticamente...");
    QFont measured = overlay.font();
    measured.setPixelSize(12);
    measured.setWeight(QFont::Medium);
    const int needed = 34 + QFontMetrics(measured).horizontalAdvance(overlay.Text()) + 16;
    assert(overlay.Text() == "Salvando automaticamente...");
    assert(overlay.width() >= needed);
    assert(overlay.width() > 136);
    std::cout << "[Teste 4b] Capsula cresceu para " << overlay.width()
              << "px e acomoda o texto do autosave: SUCESSO!" << std::endl;

    // Teste 5: Ocultação
    overlay.HideBusy();
    assert(!overlay.IsBusy());
    assert(overlay.isHidden());
    std::cout << "[Teste 5] HideBusy ocultou e parou o overlay: SUCESSO!" << std::endl;

    // Teste 5b: Progresso percentual, tons, auto-oculta e isolamento entre fontes (General vs Coop)
    overlay.ShowProgress("Carregando sala... 42% (1.8 / 4.2 MB)", 42, BusyTone::Info, BusySource::Coop);
    assert(overlay.IsBusy());
    assert(overlay.ProgressPercent() == 42);
    assert(overlay.Tone() == BusyTone::Info);
    assert(overlay.Source() == BusySource::Coop);
    assert(overlay.Text() == "Carregando sala... 42% (1.8 / 4.2 MB)");
    assert(overlay.width() > 136);
    overlay.ShowProgress("Abrindo documento... 100%", 150, BusyTone::Info, BusySource::Coop);
    assert(overlay.ProgressPercent() == 100);

    // Fonte General (ex: autosave) nao e escondida por HideBusyFor(Coop).
    overlay.ShowBusy("Salvando automaticamente...", BusySource::General);
    overlay.HideBusyFor(BusySource::Coop);
    assert(overlay.IsBusy());
    assert(overlay.Source() == BusySource::General);
    overlay.HideBusyFor(BusySource::General);
    assert(!overlay.IsBusy());

    // Alerta com auto-ocultamento.
    overlay.ShowNotice("Conexão lenta (ping 310 ms)", BusyTone::Warning, 60, BusySource::Coop);
    assert(overlay.IsBusy());
    assert(overlay.ProgressPercent() == -1);
    assert(overlay.Tone() == BusyTone::Warning);
    const auto wait_start = std::chrono::steady_clock::now();
    while (overlay.IsBusy() &&
           std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - wait_start).count() < 500) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    assert(!overlay.IsBusy());
    std::cout << "[Teste 5b] Progresso percentual, fontes e auto-ocultamento: SUCESSO!" << std::endl;

    // Teste 6: Benchmark de latência de ComputeGaussianBlur (1024x768, r=31.6)
    Canvas canvas(1024, 768);
    Layer* layer = canvas.ActiveLayer();
    for (int y = 50; y < 700; ++y) {
        for (int x = 50; x < 950; x += 4) {
            layer->Grid().SetPixel(x, y, Color32(40, 40, 40, 255));
        }
    }
    std::unordered_map<uint64_t, TilePtr> base_tiles;
    FilterRunner::CaptureLayerTiles(canvas, *layer, base_tiles, 50.0f);

    const auto t0 = std::chrono::high_resolution_clock::now();
    {
        std::unordered_map<uint64_t, TilePtr> computed;
        std::vector<std::pair<int32_t, int32_t>> dirty;
        FilterRunner::ComputeGaussianBlur(canvas, *layer, 31.6f, base_tiles, computed, dirty);
    }
    const auto t1 = std::chrono::high_resolution_clock::now();
    const double single_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "[Benchmark] Passo único ComputeGaussianBlur (1024x768, r=31.6): " << single_ms << " ms" << std::endl;

    // Simula rajada de 15 eventos de slider com coalescência single-flight (idêntico ao GaussianBlurDialog)
    const auto tb0 = std::chrono::high_resolution_clock::now();
    std::atomic<bool> worker_running{false};
    std::atomic<bool> has_pending{false};
    std::atomic<float> pending_r{0.0f};
    std::atomic<int> executed_passes{0};

    auto launch_coalesced = [&](float r, auto& self_ref) -> void {
        worker_running = true;
        has_pending = false;
        QThreadPool::globalInstance()->start([&, r]() {
            std::unordered_map<uint64_t, TilePtr> computed;
            std::vector<std::pair<int32_t, int32_t>> dirty;
            FilterRunner::ComputeGaussianBlur(canvas, *layer, r, base_tiles, computed, dirty);
            executed_passes++;
            if (has_pending.exchange(false)) {
                float next_r = pending_r.load();
                self_ref(next_r, self_ref);
            } else {
                worker_running = false;
            }
        });
    };

    for (int step = 0; step < 15; ++step) {
        float r = 5.0f + step * 1.9f;
        if (worker_running.load()) {
            pending_r = r;
            has_pending = true;
        } else {
            launch_coalesced(r, launch_coalesced);
        }
    }
    QThreadPool::globalInstance()->waitForDone();
    const auto tb1 = std::chrono::high_resolution_clock::now();
    const double burst_ms = std::chrono::duration<double, std::milli>(tb1 - tb0).count();
    std::cout << "[Benchmark] Rajada de 15 ticks de slider COM coalescência single-flight ("
              << executed_passes.load() << " passes executados): " << burst_ms << " ms" << std::endl;
    assert(executed_passes.load() <= 3);

    std::cout << "TODOS OS TESTES DE CANVAS BUSY OVERLAY PASSARAM COM SUCESSO!" << std::endl;
    return 0;
}
