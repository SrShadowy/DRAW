#include "gpu_status.hpp"

#include "../../core/base/logger.hpp"
#include <QByteArray>

namespace Draw::Gpu {
namespace {

bool view_enabled = false;
bool stamp_enabled = false;
Status status;

bool Forced(const char* name) noexcept {
    static const bool force_view = qEnvironmentVariableIntValue("DRAW_GPU_VIEW") != 0;
    static const bool force_stamp = qEnvironmentVariableIntValue("DRAW_GPU_STAMP") != 0;
    return QByteArray(name) == QByteArray("DRAW_GPU_VIEW") ? force_view : force_stamp;
}

void LogDecision(const char* feature, Backend backend, const QString& reason) {
    const char* selected = backend == Backend::OpenGl ? "OpenGL" : "CPU";
    LOG_INFO("GPU", "{}: {} ({})", feature, selected, reason.toStdString());
}

} // namespace

void Settings::SetViewEnabled(bool enabled) noexcept { view_enabled = enabled; }
void Settings::SetStampEnabled(bool enabled) noexcept { stamp_enabled = enabled; }
void Settings::Configure(bool view, bool stamp) {
    view_enabled = view;
    stamp_enabled = stamp;
    SetViewStatus(Backend::Cpu, ViewEnabled() ? QStringLiteral("aguardando vista") : QStringLiteral("desligada"));
    SetStampStatus(Backend::Cpu, StampEnabled() ? QStringLiteral("aguardando traço") : QStringLiteral("desligado"));
}
bool Settings::ViewEnabled() noexcept { return view_enabled || Forced("DRAW_GPU_VIEW"); }
bool Settings::StampEnabled() noexcept { return stamp_enabled || Forced("DRAW_GPU_STAMP"); }
Status Settings::CurrentStatus() { return status; }

void Settings::SetViewStatus(Backend backend, QString reason) {
    if (status.view != backend || status.view_reason != reason) {
        status.view = backend;
        status.view_reason = std::move(reason);
        LogDecision("Vista", backend, status.view_reason);
    }
}

void Settings::SetStampStatus(Backend backend, QString reason) {
    if (status.stamp != backend || status.stamp_reason != reason) {
        status.stamp = backend;
        status.stamp_reason = std::move(reason);
        LogDecision("Carimbo", backend, status.stamp_reason);
    }
}

} // namespace Draw::Gpu
