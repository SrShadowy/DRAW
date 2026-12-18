#include "window_system_flush.hpp"

#include <QGuiApplication>
#include <QLibrary>

#if defined(Q_OS_LINUX) && QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#  if QT_CONFIG(wayland)
#    define DRAW_HAS_WAYLAND_FLUSH 1
#  endif
#endif

namespace Draw {

#ifdef DRAW_HAS_WAYLAND_FLUSH
namespace {

using WaylandFlushFn = int (*)(wl_display*);

// O plugin do Qt já carregou a biblioteca do Wayland; achar a função pelo nome dispensa a
// biblioteca na hora de compilar (e o programa segue abrindo onde ela não existe).
WaylandFlushFn ResolveWaylandFlush() {
    return reinterpret_cast<WaylandFlushFn>(QLibrary::resolve("wayland-client", 0, "wl_display_flush"));
}

} // namespace
#endif

void FlushWindowSystem() {
#ifdef DRAW_HAS_WAYLAND_FLUSH
    if (!qGuiApp) {
        return;
    }
    const auto* wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !wayland->display()) {
        return;   // outra plataforma (X11, offscreen)
    }
    static const WaylandFlushFn flush = ResolveWaylandFlush();
    if (flush) {
        flush(wayland->display());
    }
#endif
}

} // namespace Draw
