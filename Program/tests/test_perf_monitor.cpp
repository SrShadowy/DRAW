#include "../src/ui/canvas/canvas_perf_monitor.hpp"
#include "../src/core/canvas/canvas.hpp"
#include <QApplication>
#include <QImage>
#include <QPainter>
#include <cassert>
#include <cmath>
#include <iostream>
#include <chrono>

using namespace Draw;

namespace {

// Relógio falso: o teste anda o tempo em vez de dormir (o FPS e o decaimento leem o relógio).
CanvasPerfMonitor::Clock::time_point g_fake_now{};

CanvasPerfMonitor::Clock::time_point FakeNow() noexcept {
    return g_fake_now;
}

void AdvanceMs(int ms) {
    g_fake_now += std::chrono::milliseconds(ms);
}

} // namespace

void TestInitialState() {
    std::cout << "[Teste 1] Estado inicial do CanvasPerfMonitor..." << std::endl;
    CanvasPerfMonitor mon;
    assert(!mon.IsOverlayVisible());
    assert(mon.LastDabMs() == 0.0);
    assert(mon.LastCompositeMs() == 0.0);
    assert(mon.LastPaintMs() == 0.0);
    assert(mon.LastDirtyTiles() == 0);
    assert(mon.AvgDabMs() == 0.0);
    assert(mon.AvgCompositeMs() == 0.0);
    assert(mon.DetectBottleneck() == "OK (fluido)");
    std::cout << "  -> OK!" << std::endl;
}

void TestOverlayToggle() {
    std::cout << "[Teste 2] Toggle de visibilidade do Overlay..." << std::endl;
    CanvasPerfMonitor mon;
    mon.ToggleOverlay();
    assert(mon.IsOverlayVisible());
    mon.ToggleOverlay();
    assert(!mon.IsOverlayVisible());
    mon.SetOverlayVisible(true);
    assert(mon.IsOverlayVisible());
    std::cout << "  -> OK!" << std::endl;
}

void TestDabHistoryAndAverage() {
    std::cout << "[Teste 3] Histórico de tempos de Dab e janela rolante..." << std::endl;
    CanvasPerfMonitor mon;
    mon.RecordDabTime(2.0);
    mon.RecordDabTime(4.0);
    mon.RecordDabTime(6.0);
    assert(std::abs(mon.LastDabMs() - 6.0) < 1e-4);
    assert(std::abs(mon.AvgDabMs() - 4.0) < 1e-4);

    // Preenche mais de 60 amostras (capacidade kHistoryCapacity = 60)
    for (int i = 0; i < 100; ++i) {
        mon.RecordDabTime(10.0);
    }
    assert(std::abs(mon.AvgDabMs() - 10.0) < 1e-4);
    assert(std::abs(mon.LastDabMs() - 10.0) < 1e-4);
    std::cout << "  -> OK!" << std::endl;
}

void TestCompositeHistory() {
    std::cout << "[Teste 4] Histórico de Composite e ladrilhos sujos..." << std::endl;
    CanvasPerfMonitor mon;
    mon.RecordCompositeTime(3.0, 5);
    mon.RecordCompositeTime(5.0, 12);
    assert(std::abs(mon.LastCompositeMs() - 5.0) < 1e-4);
    assert(mon.LastDirtyTiles() == 12);
    assert(std::abs(mon.AvgCompositeMs() - 4.0) < 1e-4);
    std::cout << "  -> OK!" << std::endl;
}

void TestBottleneckDetection() {
    std::cout << "[Teste 5] Detecção automática de gargalos (Dab, Composite, Paint)..." << std::endl;
    
    // Cenário 1: Fluido
    {
        CanvasPerfMonitor mon;
        mon.RecordDabTime(1.0);
        mon.RecordCompositeTime(1.5, 2);
        assert(mon.DetectBottleneck() == "OK (fluido)");
    }

    // Cenário 2: Gargalo em Dab (> 5.0 ms)
    {
        CanvasPerfMonitor mon;
        mon.RecordDabTime(6.5);
        mon.RecordCompositeTime(1.2, 2);
        assert(mon.DetectBottleneck() == "Gargalo: Dab");
    }

    // Cenário 3: Gargalo em Composite (> 8.0 ms)
    {
        CanvasPerfMonitor mon;
        mon.RecordDabTime(2.0);
        mon.RecordCompositeTime(9.5, 20);
        assert(mon.DetectBottleneck() == "Gargalo: Composite");
    }

    // Cenário 4: Gargalo em Paint (FPS baixo e Paint alto)
    {
        CanvasPerfMonitor mon;
        mon.SetClockForTest(&FakeNow);
        mon.RecordDabTime(1.0);
        mon.RecordCompositeTime(1.0, 1);
        mon.RecordPaintTime(14.0);
        // Simula FPS baixo (~33 quadros/s)
        for (int i = 0; i < 20; ++i) {
            AdvanceMs(30);
            mon.RecordFrameEnd();
        }
        assert(mon.DetectBottleneck() == "Gargalo: Paint");
    }

    std::cout << "  -> OK!" << std::endl;
}

void TestDrawOverlay() {
    std::cout << "[Teste 6] Renderização visual do Overlay sem falhas..." << std::endl;
    CanvasPerfMonitor mon;
    mon.SetOverlayVisible(true);
    mon.RecordDabTime(2.5);
    mon.RecordCompositeTime(3.1, 4);
    mon.RecordPaintTime(1.2);

    Canvas canvas(256, 256);
    QImage surface(800, 600, QImage::Format_ARGB32_Premultiplied);
    surface.fill(0);

    QPainter painter(&surface);
    mon.DrawOverlay(painter, 800, 600, &canvas, nullptr);
    painter.end();

    // Verifica que pixels não são todos transparentes no canto superior direito
    bool found_hud_pixels = false;
    for (int y = 15; y < 100; ++y) {
        for (int x = 800 - 200; x < 800 - 20; ++x) {
            if (surface.pixelColor(x, y).alpha() > 0) {
                found_hud_pixels = true;
                break;
            }
        }
        if (found_hud_pixels) break;
    }
    assert(found_hud_pixels);
    std::cout << "  -> OK!" << std::endl;
}

void TestOverlayRectAndIdleDecay() {
    std::cout << "[Teste 7] Retângulo do Overlay e decaimento em repouso (Idle)..." << std::endl;
    CanvasPerfMonitor mon;
    const QRect r = mon.GetOverlayRect(1000, 800);
    assert(r.width() >= 230);
    assert(r.height() >= 138);
    assert(r.right() <= 1000);

    mon.SetClockForTest(&FakeNow);
    for (int i = 0; i < 10; ++i) {
        AdvanceMs(16);
        mon.RecordFrameEnd();
    }
    const double active_fps = mon.CurrentFps();
    assert(active_fps > 20.0);

    // Repouso curto (0,25–0,6 s): o FPS cai, mas ainda não zera.
    AdvanceMs(300);
    mon.UpdateFps();
    assert(mon.CurrentFps() > 0.0);
    assert(mon.CurrentFps() < active_fps);

    // Repouso longo (> 0,6 s desde o último quadro): o HUD mostra 0 em vez do último FPS.
    AdvanceMs(350);
    mon.UpdateFps();
    assert(mon.CurrentFps() == 0.0);
    std::cout << "  -> OK!" << std::endl;
}

void TestCoopNetworkLine() {
    std::cout << "[Teste 8] Linha de rede/lag online no HUD F9..." << std::endl;
    CanvasPerfMonitor mon;
    mon.SetOverlayVisible(true);
    const QRect offline_rect = mon.GetOverlayRect(800, 600);
    assert(!mon.IsCoopActive());

    mon.SetCoopNetworkState(true, 2, 65, 72, false);
    assert(mon.IsCoopActive());
    assert(mon.CoopRttMs() == 65);
    assert(mon.CoopSyncMs() == 72);
    const QRect online_rect = mon.GetOverlayRect(800, 600);
    assert(online_rect.height() > offline_rect.height());

    Canvas canvas(128, 128);
    QImage surface(800, 600, QImage::Format_ARGB32_Premultiplied);
    surface.fill(0);
    QPainter painter(&surface);
    mon.DrawOverlay(painter, 800, 600, &canvas, nullptr);
    painter.end();

    mon.SetCoopNetworkState(false, 0);
    assert(!mon.IsCoopActive());
    assert(mon.GetOverlayRect(800, 600).height() == offline_rect.height());
    std::cout << "  -> OK!" << std::endl;
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    std::cout << "=== Teste de Observabilidade: CanvasPerfMonitor (F4b) ===" << std::endl;
    TestInitialState();
    TestOverlayToggle();
    TestDabHistoryAndAverage();
    TestCompositeHistory();
    TestBottleneckDetection();
    TestDrawOverlay();
    TestOverlayRectAndIdleDecay();
    TestCoopNetworkLine();
    std::cout << "=== Todos os testes do CanvasPerfMonitor passaram com sucesso! ===" << std::endl;
    return 0;
}
