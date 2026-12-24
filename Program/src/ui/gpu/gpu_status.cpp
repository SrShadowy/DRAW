#include "gpu_status.hpp"

#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"
#include <atomic>
#include <mutex>

namespace Draw::Gpu {
namespace {

std::atomic<bool> view_enabled{false};
std::atomic<bool> stamp_enabled{false};

// Backend e motivo mudam poucas vezes e levam texto: ficam atrás de uma trava. Os contadores
// andam a cada quadro e a cada carimbo: são atômicos, sem trava.
std::mutex status_mutex;
Status status;
std::atomic<uint64_t> view_tiles_uploaded{0};
std::atomic<uint64_t> stamp_tiles_uploaded{0};
std::atomic<uint64_t> readback_bytes{0};
std::atomic<uint64_t> view_texture_bytes{0};
std::atomic<uint64_t> stamp_texture_bytes{0};
std::atomic<uint64_t> most_texture_bytes{0};   // o maior total das duas frentes nesta sessão

// Lidas uma vez por processo.
bool ViewForced() noexcept {
    static const bool forced = qEnvironmentVariableIntValue(kViewEnvironmentVariable) != 0;
    return forced;
}

bool StampForced() noexcept {
    static const bool forced = qEnvironmentVariableIntValue(kStampEnvironmentVariable) != 0;
    return forced;
}

const char* BackendName(Backend backend) noexcept { return backend == Backend::OpenGl ? "OpenGL" : "CPU"; }

// Troca backend e motivo de uma frente; devolve true se a decisão mudou (e merece uma linha de log).
bool Decide(Backend& backend_slot, QString& reason_slot, Backend backend, const QString& reason) {
    const std::lock_guard<std::mutex> lock(status_mutex);
    if (backend_slot == backend && reason_slot == reason) {
        return false;
    }
    backend_slot = backend;
    reason_slot = reason;
    return true;
}

} // namespace

void Settings::SetViewEnabled(bool enabled) {
    view_enabled = enabled;
    if (!ViewEnabled()) {
        SetViewStatus(Backend::Cpu, UiText::tr("desligada"));
    }
}

void Settings::SetStampEnabled(bool enabled) {
    stamp_enabled = enabled;
    if (!StampEnabled()) {
        SetStampStatus(Backend::Cpu, UiText::tr("desligado"));
    }
}

void Settings::Configure(bool view, bool stamp) {
    const Status now = CurrentStatus();
    view_enabled = view;
    stamp_enabled = stamp;
    // Reabrir as Preferências com a frente já ativa não pode derrubar o estado para "aguardando":
    // o motivo e o backend atuais continuam valendo até a próxima escolha de verdade.
    if (!ViewEnabled()) {
        SetViewStatus(Backend::Cpu, UiText::tr("desligada"));
    } else if (now.view != Backend::OpenGl) {
        SetViewStatus(Backend::Cpu, UiText::tr("aguardando a vista"));
    }
    if (!StampEnabled()) {
        SetStampStatus(Backend::Cpu, UiText::tr("desligado"));
    } else if (now.stamp != Backend::OpenGl) {
        SetStampStatus(Backend::Cpu, UiText::tr("aguardando o traço"));
    }
}

bool Settings::ViewEnabled() noexcept { return view_enabled || ViewForced(); }
bool Settings::StampEnabled() noexcept { return stamp_enabled || StampForced(); }

Status Settings::CurrentStatus() {
    Status copy;
    {
        const std::lock_guard<std::mutex> lock(status_mutex);
        copy = status;
    }
    copy.view_tiles_uploaded = view_tiles_uploaded;
    copy.stamp_tiles_uploaded = stamp_tiles_uploaded;
    copy.readback_bytes = readback_bytes;
    copy.view_texture_bytes = view_texture_bytes;
    copy.stamp_texture_bytes = stamp_texture_bytes;
    return copy;
}

void Settings::SetViewStatus(Backend backend, const QString& reason) {
    if (Decide(status.view, status.view_reason, backend, reason)) {
        LOG_INFO("GPU", "Vista: {} ({})", BackendName(backend), reason.toStdString());
    }
}

void Settings::SetStampStatus(Backend backend, const QString& reason) {
    if (Decide(status.stamp, status.stamp_reason, backend, reason)) {
        LOG_INFO("GPU", "Pincelada: {} ({})", BackendName(backend), reason.toStdString());
    }
}

void Settings::CountUploadedTiles(Front front, uint64_t tiles) noexcept {
    (front == Front::View ? view_tiles_uploaded : stamp_tiles_uploaded) += tiles;
}

void Settings::CountReadback(uint64_t bytes) noexcept { readback_bytes += bytes; }

void Settings::SetTextureBytes(Front front, uint64_t bytes) noexcept {
    (front == Front::View ? view_texture_bytes : stamp_texture_bytes) = bytes;
    const uint64_t in_use = TextureBytesInUse();
    uint64_t most = most_texture_bytes.load();
    while (in_use > most && !most_texture_bytes.compare_exchange_weak(most, in_use)) {
    }
}

uint64_t Settings::TextureBytes(Front front) noexcept {
    return front == Front::View ? view_texture_bytes.load() : stamp_texture_bytes.load();
}

uint64_t Settings::MostTextureBytesHeld() noexcept { return most_texture_bytes.load(); }

uint64_t Settings::TextureBytesInUse() noexcept {
    return view_texture_bytes.load() + stamp_texture_bytes.load();
}

} // namespace Draw::Gpu
