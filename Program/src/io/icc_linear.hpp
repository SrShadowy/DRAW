#pragma once

#include <cstdint>
#include <vector>

namespace Draw {

// O perfil ICC guarda a cor em luz linear (curva 1,0)? É o padrão do Krita em 16 bits. Só a curva
// interessa aqui: as cores primárias do perfil não são convertidas.
[[nodiscard]] bool IccIsLinear(const std::vector<uint8_t>& icc) noexcept;

// Luz linear de 16 bits para sRGB de 8 bits, por tabela.
[[nodiscard]] uint8_t LinearToSrgb8(uint16_t linear) noexcept;

} // namespace Draw
