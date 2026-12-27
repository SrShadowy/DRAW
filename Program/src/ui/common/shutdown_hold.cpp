#include "shutdown_hold.hpp"

#include <QString>
#include <QWidget>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Draw {

#if defined(_WIN32)

ShutdownHold::ShutdownHold(QWidget& window, const QString& reason) {
    const HWND hwnd = reinterpret_cast<HWND>(window.winId());
    if (ShutdownBlockReasonCreate(hwnd, reinterpret_cast<LPCWSTR>(reason.utf16()))) {
        native_window_ = hwnd;
    }
}

ShutdownHold::~ShutdownHold() {
    if (native_window_) {
        ShutdownBlockReasonDestroy(static_cast<HWND>(native_window_));
    }
}

#else

ShutdownHold::ShutdownHold(QWidget&, const QString&) {}
ShutdownHold::~ShutdownHold() = default;

#endif

} // namespace Draw
