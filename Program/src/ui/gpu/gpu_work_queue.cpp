#include "gpu_work_queue.hpp"

#if QT_CONFIG(opengl)
#include "../../core/base/logger.hpp"
#include <QElapsedTimer>

namespace Draw::Gpu {

namespace {

// Acima do prazo em que o Windows reinicia um driver parado (2 s): a espera não é para sempre.
constexpr GLuint64 kLongestWaitNs = 5'000'000'000;
// Um bloco que demora isto está perto daquele prazo: vai para o log.
constexpr qint64 kSlowBlockMs = 500;

} // namespace

void WorkQueue::Submit(QOpenGLExtraFunctions* gl, int64_t pixels) {
    pixels_ += pixels;
    if (pixels_ < kWorkPixelsPerFence) {
        return;
    }
    pixels_ = 0;
    if (const GLsync fence = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)) {
        fences_.push_back(fence);
    }
    gl->glFlush();   // a placa começa já
    while (fences_.size() > kMaxFencesInFlight) {
        WaitOldest(gl);
    }
}

void WorkQueue::WaitOldest(QOpenGLExtraFunctions* gl) {
    QElapsedTimer clock;
    clock.start();
    const GLenum result = gl->glClientWaitSync(fences_.front(), GL_SYNC_FLUSH_COMMANDS_BIT, kLongestWaitNs);
    gl->glDeleteSync(fences_.front());
    fences_.pop_front();
    const bool finished = result == GL_ALREADY_SIGNALED || result == GL_CONDITION_SATISFIED;
    if (!warned_ && (!finished || clock.elapsed() >= kSlowBlockMs)) {
        warned_ = true;
        LOG_WARN("GPU", "A placa {} depois de {} ms de espera no traço", finished ? "só terminou" : "não terminou",
                 clock.elapsed());
    }
}

void WorkQueue::Clear(QOpenGLExtraFunctions* gl) {
    for (const GLsync fence : fences_) {
        gl->glDeleteSync(fence);
    }
    fences_.clear();
    pixels_ = 0;
    warned_ = false;
}

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
