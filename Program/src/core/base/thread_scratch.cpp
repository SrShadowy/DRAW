#include "thread_scratch.hpp"

#include <new>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

namespace Draw {

#if defined(_WIN32)

ThreadSlot::ThreadSlot(Destroy destroy) : key_(FlsAlloc(destroy)) {
    if (key_ == FLS_OUT_OF_INDEXES) {
        throw std::bad_alloc();
    }
}

void* ThreadSlot::Get() const noexcept { return FlsGetValue(key_); }

void ThreadSlot::Set(void* value) const {
    if (!FlsSetValue(key_, value)) {
        throw std::bad_alloc();
    }
}

#else

ThreadSlot::ThreadSlot(Destroy destroy) {
    pthread_key_t key{};
    if (pthread_key_create(&key, destroy) != 0) {
        throw std::bad_alloc();
    }
    key_ = static_cast<uint32_t>(key);
}

void* ThreadSlot::Get() const noexcept { return pthread_getspecific(static_cast<pthread_key_t>(key_)); }

void ThreadSlot::Set(void* value) const {
    if (pthread_setspecific(static_cast<pthread_key_t>(key_), value) != 0) {
        throw std::bad_alloc();
    }
}

#endif

} // namespace Draw
