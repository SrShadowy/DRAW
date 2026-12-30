#pragma once

#include <string>
#include <chrono>
#include <cstddef>
#include <deque>
#include <utility>
#include <QRect>
#include <QString>
#include <QTimer>

class QPainter;
class QWidget;

namespace Draw {

class Canvas;
class Renderer;

// Monitor de performance e observabilidade do Canvas (F4b).
// Coleta métricas de tempo por fase (Dab, Composite, Paint),
// calcula FPS e renderiza o HUD de diagnóstico em tempo real (F9).
class CanvasPerfMonitor {
public:
    using Clock = std::chrono::high_resolution_clock;
    using NowFn = Clock::time_point (*)() noexcept;

    CanvasPerfMonitor();
    ~CanvasPerfMonitor();

    void Attach(QWidget* widget) noexcept;

    [[nodiscard]] bool IsOverlayVisible() const noexcept { return is_overlay_visible_; }
    void ToggleOverlay() noexcept;
    // Tecla que o rodapé mostra para fechar (vem dos atalhos editáveis); vazia, a linha não aparece.
    void SetCloseKey(const QString& key) { close_key_ = key; }
    void SetOverlayVisible(bool visible) noexcept;

    void RecordDabTime(double ms) noexcept;
    void RecordCompositeTime(double ms, size_t dirty_tiles) noexcept;
    void RecordPaintTime(double ms) noexcept;
    void RecordFrameEnd() noexcept;
    void SetCoopNetworkState(bool active, int peer_count, int rtt_ms = -1,
                             int sync_ms = -1, bool stalled = false) noexcept;

    // Recalcula o FPS no instante atual (com o decaimento em repouso). O timer do HUD chama a
    // cada tique; fica público para o teste conferir o decaimento sem depender do timer.
    void UpdateFps() noexcept;
    // Relógio dos quadros: o teste troca por um relógio falso e anda o tempo sem dormir.
    void SetClockForTest(NowFn now) noexcept { now_ = now; }

    // Traço pintado que a tela ainda não mostrou. MarkUnshownWork guarda o instante do primeiro
    // (não remarca enquanto houver um esperando), RecordFrameEnd zera a espera e UnshownWorkMs diz
    // há quanto tempo ele espera (0 sem nada esperando).
    void MarkUnshownWork() noexcept;
    void ClearUnshownWork() noexcept { has_unshown_work_ = false; }
    [[nodiscard]] bool HasUnshownWork() const noexcept { return has_unshown_work_; }
    [[nodiscard]] double UnshownWorkMs() const noexcept;
    // Tempo gasto repintando no meio de um passo do traço: quem mede o passo desconta, para o
    // tempo de carimbo do HUD continuar sendo só o do motor. Take devolve e zera.
    void AddStrokePresentMs(double ms) noexcept { stroke_present_ms_ += ms; }
    [[nodiscard]] double TakeStrokePresentMs() noexcept { return std::exchange(stroke_present_ms_, 0.0); }

    [[nodiscard]] double CurrentFps() const noexcept { return smoothed_fps_; }
    [[nodiscard]] double LastDabMs() const noexcept { return last_dab_ms_; }
    [[nodiscard]] double LastCompositeMs() const noexcept { return last_composite_ms_; }
    [[nodiscard]] double LastPaintMs() const noexcept { return last_paint_ms_; }
    [[nodiscard]] size_t LastDirtyTiles() const noexcept { return last_dirty_tiles_; }
    [[nodiscard]] bool IsCoopActive() const noexcept { return coop_active_; }
    // A partir daqui a latência aparece em vermelho: o mesmo limite do aviso de conexão lenta.
    void SetCoopSlowRtt(int slow_rtt_ms) noexcept { coop_slow_rtt_ms_ = slow_rtt_ms; }
    [[nodiscard]] int CoopSlowRttMs() const noexcept { return coop_slow_rtt_ms_; }
    [[nodiscard]] int CoopRttMs() const noexcept { return coop_rtt_ms_; }
    [[nodiscard]] int CoopSyncMs() const noexcept { return coop_sync_ms_; }
    [[nodiscard]] double AvgDabMs() const noexcept;
    [[nodiscard]] double AvgCompositeMs() const noexcept;
    [[nodiscard]] std::string DetectBottleneck() const;

    [[nodiscard]] QRect GetOverlayRect(int widget_w, int widget_h) const noexcept;
    [[nodiscard]] bool IsHudTickInFlight() const noexcept { return is_hud_tick_in_flight_; }
    void ClearHudTickInFlight() noexcept { is_hud_tick_in_flight_ = false; }

    void DrawOverlay(QPainter& painter, int widget_w, int widget_h,
                     const Canvas* canvas, const Renderer* renderer);

private:
    QString close_key_;
    void OnTimerTick();
    static Clock::time_point SystemNow() noexcept { return Clock::now(); }

    QWidget* parent_widget_ = nullptr;
    QTimer timer_;
    bool is_overlay_visible_ = false;
    bool is_hud_tick_in_flight_ = false;

    double last_dab_ms_ = 0.0;
    double last_composite_ms_ = 0.0;
    double last_paint_ms_ = 0.0;
    size_t last_dirty_tiles_ = 0;

    std::deque<double> dab_history_;
    std::deque<double> composite_history_;
    static constexpr size_t kHistoryCapacity = 60;

    NowFn now_ = &SystemNow;
    std::deque<Clock::time_point> frame_times_;
    Clock::time_point last_frame_time_;
    bool has_last_frame_time_ = false;
    double smoothed_fps_ = 60.0;
    Clock::time_point unshown_work_since_;
    bool has_unshown_work_ = false;
    double stroke_present_ms_ = 0.0;

    bool coop_active_ = false;
    int coop_peer_count_ = 0;
    int coop_rtt_ms_ = -1;
    int coop_slow_rtt_ms_ = 250;
    int coop_sync_ms_ = -1;
    bool coop_stalled_ = false;
};

} // namespace Draw
