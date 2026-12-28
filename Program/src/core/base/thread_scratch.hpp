#pragma once

#include <cstdint>
#include <memory>

namespace Draw {

// Um ponteiro por thread, entregue a `destroy` quando a thread termina. Vale até o fim do processo.
class ThreadSlot {
public:
    using Destroy = void (*)(void*);
    explicit ThreadSlot(Destroy destroy);
    ThreadSlot(const ThreadSlot&) = delete;
    ThreadSlot& operator=(const ThreadSlot&) = delete;

    [[nodiscard]] void* Get() const noexcept;
    void Set(void* value) const;

private:
    uint32_t key_ = 0;
};

// Rascunho reaproveitado por thread, no lugar de `thread_local` com destrutor (std::vector e afins).
// No MinGW 13 do kit do Qt a memória da variável `thread_local` é liberada antes do destrutor dela: o
// destrutor lê lixo e libera um endereço qualquer, e o Windows derruba o programa quando o OpenMP
// encerra uma thread. `thread_local` de tipo sem destrutor (número, struct simples) pode continuar.
// Usar como `static ThreadScratch<T> scratch;`.
template <typename T>
class ThreadScratch {
public:
    [[nodiscard]] T& Get() {
        void* value = slot_.Get();
        if (value == nullptr) {
            auto created = std::make_unique<T>();
            slot_.Set(created.get());
            value = created.release();
        }
        return *static_cast<T*>(value);
    }

private:
    ThreadSlot slot_{[](void* value) { delete static_cast<T*>(value); }};
};

} // namespace Draw
