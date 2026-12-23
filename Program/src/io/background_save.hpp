#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace Draw {

// Gravações pequenas que acontecem durante o uso (layout, perfis, preferências), fora da thread da
// interface. Cada uma espera o disco confirmar (AtomicFileWriter), e isso parava a janela logo depois
// de trocar de cor. Uma fila só por processo, em ordem: dois arquivos nunca são gravados ao mesmo tempo.
//
// Quem LÊ ou grava direto um arquivo que pode estar na fila chama Wait() antes; quem fecha, também.
class BackgroundSave {
public:
    [[nodiscard]] static BackgroundSave& Shared();
    BackgroundSave() = default;
    ~BackgroundSave();   // termina o que está na fila
    BackgroundSave(const BackgroundSave&) = delete;
    BackgroundSave& operator=(const BackgroundSave&) = delete;

    // `save` leva uma cópia do que vai gravar: roda em outra thread. Com uma gravação do mesmo `path`
    // ainda esperando a vez, a nova fica no lugar dela.
    void Post(const std::string& path, std::function<void()> save);
    // Volta com a fila vazia e a última gravação terminada. Não chamar de dentro de um `save`.
    void Wait();

private:
    void Run();

    std::mutex mutex_;
    std::condition_variable idle_;
    std::vector<std::pair<std::string, std::function<void()>>> queue_;
    std::thread worker_;       // vive só enquanto há o que gravar
    bool running_ = false;     // sob mutex_
};

} // namespace Draw
