#include "gpu_dab_state.hpp"


#if QT_CONFIG(opengl)
#include "gpu_context.hpp"
#endif

// GpuDabAccelerator: devolver a memória de vídeo que o carimbo guarda entre traços.
// Separado de gpu_dab_accelerator.cpp (teto G5).

namespace Draw {

#if QT_CONFIG(opengl)

GpuDabAccelerator::GpuDabAccelerator() : state_(std::make_unique<State>()) {
    State& s = *state_;
    s.idle_timer.setSingleShot(true);
    s.idle_timer.setInterval(Gpu::kIdleReleaseMs);
    QObject::connect(&s.idle_timer, &QTimer::timeout, &s.idle_timer, [this]() { ReleaseIdleMemory(); });
    // A outra frente pede o espaço na hora quando ele faltar (a vista, antes de desistir da placa).
    Gpu::Context::AddReclaimer(this, [this]() { ReleaseIdleMemory(); });
}

GpuDabAccelerator::~GpuDabAccelerator() { Gpu::Context::RemoveReclaimer(this); }

void GpuDabAccelerator::ReleaseIdleMemory() {
    State& s = *state_;
    s.idle_timer.stop();
    if (s.session.InSession() || !s.session.MakeCurrent()) {
        return;   // no meio de um traço nada é devolvido
    }
    s.session.ReleaseIdle();
    s.selection.Drop();
    s.ReportTextureBytes();
}

#else

GpuDabAccelerator::GpuDabAccelerator() : state_(std::make_unique<State>()) {}
GpuDabAccelerator::~GpuDabAccelerator() = default;
void GpuDabAccelerator::ReleaseIdleMemory() {}

#endif // QT_CONFIG(opengl)

} // namespace Draw
