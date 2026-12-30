#include "canvas_perf_monitor.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/layers/layer.hpp"
#include "../gpu/gpu_memory_policy.hpp"
#include "../gpu/gpu_status.hpp"
#include "../../core/base/ui_text_mark.hpp"
#include "../common/ui_text.hpp"
#include <QPainter>
#include <QFont>
#include <QColor>
#include <QString>
#include <QWidget>
#include <numeric>
//#include <cmath>
#include <algorithm>

namespace Draw {

namespace {
constexpr int kHudBoxW = 400;   // cabe a linha de contadores da placa sem cortar o "vídeo … MB"
constexpr int kHudLineH = 17;
constexpr int kHudBaseBoxH = 189 + kHudLineH;   // + a linha dos contadores da placa
constexpr int kHudMargin = 12;
constexpr int kNetGoodRttMs = 80;
} // namespace

CanvasPerfMonitor::CanvasPerfMonitor() {
    timer_.setInterval(60);
    timer_.callOnTimeout([this]() {
        OnTimerTick();
    });
}

CanvasPerfMonitor::~CanvasPerfMonitor() {
    timer_.stop();
}

void CanvasPerfMonitor::Attach(QWidget* widget) noexcept {
    parent_widget_ = widget;
}

void CanvasPerfMonitor::ToggleOverlay() noexcept {
    SetOverlayVisible(!is_overlay_visible_);
}

void CanvasPerfMonitor::SetOverlayVisible(bool visible) noexcept {
    if (is_overlay_visible_ == visible) {
        return;
    }
    is_overlay_visible_ = visible;
    if (is_overlay_visible_) {
        timer_.start(50);
        if (parent_widget_) {
            parent_widget_->update(GetOverlayRect(parent_widget_->width(), parent_widget_->height()));
        }
    } else {
        timer_.stop();
        if (parent_widget_) {
            parent_widget_->update(GetOverlayRect(parent_widget_->width(), parent_widget_->height()));
        }
    }
}

void CanvasPerfMonitor::OnTimerTick() {
    if (!is_overlay_visible_ || !parent_widget_) {
        timer_.stop();
        return;
    }
    UpdateFps();
    is_hud_tick_in_flight_ = true;
    parent_widget_->update(GetOverlayRect(parent_widget_->width(), parent_widget_->height()));
}

QRect CanvasPerfMonitor::GetOverlayRect(int widget_w, int widget_h) const noexcept {
    Q_UNUSED(widget_h);
    const int box_h = coop_active_ ? (kHudBaseBoxH + kHudLineH) : kHudBaseBoxH;
    int x = widget_w - kHudBoxW - kHudMargin;
    int y = kHudMargin;
    if (x < kHudMargin) {
        x = kHudMargin;
    }
    return QRect(x - 2, y - 2, kHudBoxW + 4, box_h + 4);
}

void CanvasPerfMonitor::SetCoopNetworkState(bool active, int peer_count, int rtt_ms,
                                            int sync_ms, bool stalled) noexcept {
    if (coop_active_ == active && coop_peer_count_ == peer_count && coop_rtt_ms_ == rtt_ms &&
        coop_sync_ms_ == sync_ms && coop_stalled_ == stalled) {
        return;
    }
    const QRect prev_rect = parent_widget_
        ? GetOverlayRect(parent_widget_->width(), parent_widget_->height())
        : QRect();
    coop_active_ = active;
    coop_peer_count_ = peer_count;
    coop_rtt_ms_ = rtt_ms;
    coop_sync_ms_ = sync_ms;
    coop_stalled_ = stalled;
    if (parent_widget_ && is_overlay_visible_) {
        const QRect next_rect = GetOverlayRect(parent_widget_->width(), parent_widget_->height());
        parent_widget_->update(prev_rect.united(next_rect));
    }
}

void CanvasPerfMonitor::RecordDabTime(double ms) noexcept {
    last_dab_ms_ = ms;
    dab_history_.push_back(ms);
    if (dab_history_.size() > kHistoryCapacity) {
        dab_history_.pop_front();
    }
}

void CanvasPerfMonitor::RecordCompositeTime(double ms, size_t dirty_tiles) noexcept {
    last_composite_ms_ = ms;
    last_dirty_tiles_ = dirty_tiles;
    composite_history_.push_back(ms);
    if (composite_history_.size() > kHistoryCapacity) {
        composite_history_.pop_front();
    }
}

void CanvasPerfMonitor::RecordPaintTime(double ms) noexcept {
    last_paint_ms_ = ms;
}

void CanvasPerfMonitor::RecordFrameEnd() noexcept {
    const auto now = now_();
    frame_times_.push_back(now);
    while (!frame_times_.empty() &&
           std::chrono::duration<double>(now - frame_times_.front()).count() > 0.8) {
        frame_times_.pop_front();
    }
    last_frame_time_ = now;
    has_last_frame_time_ = true;
    has_unshown_work_ = false;
    UpdateFps();
}

void CanvasPerfMonitor::MarkUnshownWork() noexcept {
    if (has_unshown_work_) {
        return;
    }
    unshown_work_since_ = now_();
    has_unshown_work_ = true;
}

double CanvasPerfMonitor::UnshownWorkMs() const noexcept {
    if (!has_unshown_work_) {
        return 0.0;
    }
    return std::chrono::duration<double, std::milli>(now_() - unshown_work_since_).count();
}

void CanvasPerfMonitor::UpdateFps() noexcept {
    const auto now = now_();
    while (!frame_times_.empty() &&
           std::chrono::duration<double>(now - frame_times_.front()).count() > 0.8) {
        frame_times_.pop_front();
    }

    if (!has_last_frame_time_ || frame_times_.size() < 2) {
        smoothed_fps_ = 0.0;
        return;
    }

    const double idle_s = std::chrono::duration<double>(now - last_frame_time_).count();
    if (idle_s > 0.25) {
        const double decay = std::max(0.0, 1.0 - (idle_s - 0.25) / 0.35);
        smoothed_fps_ *= decay;
        if (smoothed_fps_ < 0.5) {
            smoothed_fps_ = 0.0;
        }
        return;
    }

    const double span_s = std::chrono::duration<double>(frame_times_.back() - frame_times_.front()).count();
    if (span_s > 0.015) {
        const double raw_fps = static_cast<double>(frame_times_.size() - 1) / span_s;
        smoothed_fps_ = smoothed_fps_ * 0.75 + raw_fps * 0.25;
    }
}

double CanvasPerfMonitor::AvgDabMs() const noexcept {
    if (dab_history_.empty()) {
        return 0.0;
    }
    const double sum = std::accumulate(dab_history_.begin(), dab_history_.end(), 0.0);
    return sum / static_cast<double>(dab_history_.size());
}

double CanvasPerfMonitor::AvgCompositeMs() const noexcept {
    if (composite_history_.empty()) {
        return 0.0;
    }
    const double sum = std::accumulate(composite_history_.begin(), composite_history_.end(), 0.0);
    return sum / static_cast<double>(composite_history_.size());
}

std::string CanvasPerfMonitor::DetectBottleneck() const {
    const double avg_dab = AvgDabMs();
    const double avg_comp = AvgCompositeMs();

    if (avg_dab > 5.0 && avg_dab >= avg_comp) {
        return DRAW_UI_TEXT("Draw::UiText", "Gargalo: Dab");
    }
    if (avg_comp > 8.0) {
        return DRAW_UI_TEXT("Draw::UiText", "Gargalo: Composite");
    }
    if (smoothed_fps_ > 0.1 && smoothed_fps_ < 45.0 && last_paint_ms_ > 12.0) {
        return DRAW_UI_TEXT("Draw::UiText", "Gargalo: Paint");
    }
    return DRAW_UI_TEXT("Draw::UiText", "OK (fluido)");
}

void CanvasPerfMonitor::DrawOverlay(QPainter& painter, int widget_w, int widget_h,
                                     const Canvas* canvas, const Renderer* /*renderer*/) {
    if (!is_overlay_visible_) {
        return;
    }

    painter.save();

    const QRect rect = GetOverlayRect(widget_w, widget_h);
    const int x = rect.x() + 2;
    const int y = rect.y() + 2;
    const int box_w = rect.width() - 4;
    const int box_h = rect.height() - 4;

    painter.setPen(QPen(QColor(60, 68, 88), 1));
    painter.setBrush(QColor(18, 20, 28, 220));
    painter.drawRoundedRect(x, y, box_w, box_h, 6, 6);

    QFont font("Monospace", 9);
    font.setStyleHint(QFont::Monospace);
    painter.setFont(font);

    const int text_x = x + 12;
    int text_y = y + 20;
    constexpr int kLineH = kHudLineH;

    const double fps = smoothed_fps_;
    const QColor fps_color = (fps >= 55.0) ? QColor(70, 230, 110) :
                             (fps >= 30.0) ? QColor(240, 200, 60) :
                             (fps > 0.1)   ? QColor(240, 70, 70) :
                                             QColor(140, 150, 170);

    painter.setPen(fps_color);
    if (fps <= 0.1) {
        painter.drawText(text_x, text_y, UiText::tr("FPS: 0.0 (Repouso)"));
    } else {
        painter.drawText(text_x, text_y, QString("FPS: %1").arg(fps, 0, 'f', 1));
    }

    text_y += kLineH;
    painter.setPen(QColor(220, 225, 235));
    painter.drawText(text_x, text_y,
                     UiText::tr("Dab:  %1 ms (méd: %2)")
                         .arg(last_dab_ms_, 0, 'f', 2)
                         .arg(AvgDabMs(), 0, 'f', 2));

    text_y += kLineH;
    painter.drawText(text_x, text_y,
                     UiText::tr("Comp: %1 ms (%2 ladr.)")
                         .arg(last_composite_ms_, 0, 'f', 2)
                         .arg(last_dirty_tiles_));

    text_y += kLineH;
    painter.drawText(text_x, text_y,
                     QString("Paint:%1 ms")
                         .arg(last_paint_ms_, 0, 'f', 2));

    text_y += kLineH;
    const Gpu::Status gpu = Gpu::Settings::CurrentStatus();
    painter.setPen(QColor(170, 205, 245));
    painter.drawText(text_x, text_y,
                     QString("GPU V:%1 · C:%2")
                         .arg(gpu.view == Gpu::Backend::OpenGl ? QStringLiteral("GL") : QStringLiteral("CPU"))
                         .arg(gpu.stamp == Gpu::Backend::OpenGl ? QStringLiteral("GL") : QStringLiteral("CPU")));

    text_y += kLineH;
    painter.setPen(QColor(170, 180, 200));
    painter.drawText(text_x, text_y, QString("V: %1").arg(gpu.view_reason));

    text_y += kLineH;
    painter.drawText(text_x, text_y, QString("C: %1").arg(gpu.stamp_reason));

    text_y += kLineH;
    painter.drawText(text_x, text_y,
                     UiText::tr("env %1+%2 · lido %3 MB · vídeo %4 MB")
                         .arg(gpu.view_tiles_uploaded)
                         .arg(gpu.stamp_tiles_uploaded)
                         .arg(gpu.readback_bytes / Gpu::kBytesPerMegabyte)
                         .arg((gpu.view_texture_bytes + gpu.stamp_texture_bytes) / Gpu::kBytesPerMegabyte));

    text_y += kLineH;
    const std::string bottleneck = DetectBottleneck();
    const QColor b_color = (bottleneck == "OK (fluido)") ? QColor(80, 220, 120) : QColor(255, 140, 60);
    painter.setPen(b_color);
    painter.drawText(text_x, text_y, UiText::FromEngine(bottleneck));

    text_y += kLineH;
    size_t active_tiles = 0;
    size_t ram_bytes = 0;
    if (canvas) {
        ram_bytes = canvas->TotalMemoryBytes();
        for (size_t i = 0; i < canvas->LayerCount(); ++i) {
            if (const auto* lay = canvas->GetLayer(i)) {
                active_tiles += lay->Grid().ActiveTileCount();
                if (lay->HasMask()) {
                    active_tiles += lay->MaskGrid().ActiveTileCount();
                }
            }
        }
    }
    const double ram_mb = static_cast<double>(ram_bytes) / (1024.0 * 1024.0);
    painter.setPen(QColor(160, 170, 190));
    painter.drawText(text_x, text_y,
                     QString("RAM: %1 MB (%2 tiles)")
                         .arg(ram_mb, 0, 'f', 1)
                         .arg(active_tiles));

    if (coop_active_) {
        text_y += kLineH;
        QColor net_color(160, 170, 190);
        QString net_text;
        if (coop_stalled_) {
            net_color = QColor(240, 70, 70);
            net_text = UiText::tr("Rede: instável (sem resp.)");
        } else if (coop_rtt_ms_ < 0) {
            net_text = (coop_peer_count_ <= 1)
                ? UiText::tr("Rede: aguardando peer...")
                : UiText::tr("Rede: medindo... (%1p)").arg(coop_peer_count_);
        } else {
            net_color = (coop_rtt_ms_ < kNetGoodRttMs) ? QColor(70, 230, 110)
                      : (coop_rtt_ms_ < coop_slow_rtt_ms_) ? QColor(240, 200, 60)
                                                       : QColor(240, 70, 70);
            if (coop_sync_ms_ >= 0) {
                net_text = UiText::tr("Rede: %1ms · sync %2ms").arg(coop_rtt_ms_).arg(coop_sync_ms_);
            } else {
                net_text = UiText::tr("Rede: %1 ms · %2 %3")
                    .arg(coop_rtt_ms_)
                    .arg(coop_peer_count_)
                    .arg(coop_peer_count_ == 1 ? "peer" : "peers");
            }
        }
        painter.setPen(net_color);
        painter.drawText(text_x, text_y, net_text);
    }

    text_y += kLineH;
    painter.setPen(QColor(110, 120, 140));
    QFont small_font("Monospace", 8);
    painter.setFont(small_font);
    if (!close_key_.isEmpty()) {
        painter.drawText(text_x, text_y, UiText::tr("[%1] Fechar HUD de Perf").arg(close_key_));
    }

    painter.restore();
}

} // namespace Draw
