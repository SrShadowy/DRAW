#pragma once

#include <QString>

namespace Draw::Gpu {

enum class Backend { Cpu, OpenGl };

struct Status {
    Backend view = Backend::Cpu;
    Backend stamp = Backend::Cpu;
    QString view_reason = QStringLiteral("desligada");
    QString stamp_reason = QStringLiteral("desligada");
};

class Settings {
public:
    static void Configure(bool view_enabled, bool stamp_enabled);
    static void SetViewEnabled(bool enabled) noexcept;
    static void SetStampEnabled(bool enabled) noexcept;
    [[nodiscard]] static bool ViewEnabled() noexcept;
    [[nodiscard]] static bool StampEnabled() noexcept;
    [[nodiscard]] static Status CurrentStatus();
    static void SetViewStatus(Backend backend, QString reason);
    static void SetStampStatus(Backend backend, QString reason);
};

} // namespace Draw::Gpu
