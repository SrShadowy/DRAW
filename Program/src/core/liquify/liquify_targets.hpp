#pragma once

#include <cstdint>

namespace Draw {

// F22 — quais camadas a ferramenta Liquify deforma (escolha do painel da ferramenta).
enum class LiquifyTargets : uint8_t {
    // A camada ativa, as marcadas no painel de camadas e, onde uma delas é pasta, tudo o que está
    // dentro: as mesmas de mover e transformar (CollectGestureTargets).
    Selected = 0,
    // Todas as camadas à mostra, seja qual for a ativa (CollectVisibleRasterTargets).
    Visible
};

} // namespace Draw
