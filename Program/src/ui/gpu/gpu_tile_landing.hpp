#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)
#include "gpu_tile_readback.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Draw::Gpu {

// A volta dos pixels aos ladrilhos SEM esperar pela placa: cada passo encomenda um bloco e recolhe os
// que já chegaram. TileReadback traz tudo de uma vez e só volta com tudo gravado; num traço gigante
// isso são centenas de MB e a janela parava ao soltar a caneta.
//
// Quem ficou para trás vem primeiro: durante o traço só entram ladrilhos em que o pincel não encosta
// há alguns carimbos; depois do último carimbo, todos. Um ladrilho riscado de novo com o bloco a
// caminho não perde nada: aquele bloco é ignorado para ele, que segue atrasado.
class TileLanding {
public:
    using AheadMap = std::unordered_map<uint64_t, TileRegion>;

    TileLanding() = default;
    ~TileLanding() { Reset(); }
    TileLanding(const TileLanding&) = delete;
    TileLanding& operator=(const TileLanding&) = delete;

    // Um passo, com a camada ligada como alvo de leitura. `stamp`: o carimbo mais recente do traço;
    // `stroke_over`: não vem mais nenhum. Devolve os bytes encomendados agora.
    size_t Step(QOpenGLExtraFunctions* gl, AheadMap& ahead, uint32_t stamp, bool stroke_over);
    // Espera só os blocos que já estão a caminho e os grava.
    void Finish(AheadMap& ahead);
    // Solta os blocos. Pede o contexto corrente.
    void Reset() noexcept;

private:
    static constexpr size_t kSlots = 2;
    static constexpr size_t kSlotTiles = 64;   // 16 MB por bloco

    struct Item {
        uint64_t key = 0;
        uint32_t stamp = 0;   // o carimbo que o ladrilho tinha ao ser encomendado
        size_t offset = 0;    // onde o trecho começa no bloco
    };
    struct Slot {
        GLuint buffer = 0;
        size_t capacity = 0;
        GLsync arrived = nullptr;
        std::vector<Item> items;   // vazio = bloco livre
    };

    // true = o bloco ficou livre (já chegou, ou `wait`).
    bool Collect(Slot& slot, AheadMap& ahead, bool wait);
    size_t Order(Slot& slot, const AheadMap& ahead, uint32_t stamp, bool stroke_over);
    [[nodiscard]] bool OnTheWay(uint64_t key, uint32_t stamp) const noexcept;

    QOpenGLExtraFunctions* gl_ = nullptr;
    QOpenGLContext* owner_ = nullptr;
    std::array<Slot, kSlots> slots_{};
};

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
