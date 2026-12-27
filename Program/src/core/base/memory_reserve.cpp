#include "memory_reserve.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <new>

namespace Draw::MemoryReserve {

namespace {

std::mutex g_mutex;
void* g_block = nullptr;     // com g_mutex
uint64_t g_releases = 0;     // com g_mutex
std::atomic<bool> g_spent{false};

// A última soltura que esta thread já aproveitou: duas threads que falham juntas ganham as duas
// uma nova tentativa, e não só a que chegou primeiro.
thread_local uint64_t t_seen_release = 0;

void OnNewFailed() {
    if (!Release()) {
        throw std::bad_alloc();
    }
}

} // namespace

bool Arm() {
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_block) {
        g_block = std::malloc(kReserveBytes);
        if (!g_block) {
            return false;
        }
        std::set_new_handler(&OnNewFailed);
    }
    g_spent.store(false, std::memory_order_relaxed);
    return true;
}

bool Release() noexcept {
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (g_block) {
        std::free(g_block);
        g_block = nullptr;
        ++g_releases;
        g_spent.store(true, std::memory_order_relaxed);
    }
    if (t_seen_release == g_releases) {
        return false;
    }
    t_seen_release = g_releases;
    return true;
}

bool IsSpent() noexcept {
    return g_spent.load(std::memory_order_relaxed);
}

} // namespace Draw::MemoryReserve
