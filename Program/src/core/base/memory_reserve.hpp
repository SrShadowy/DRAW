#pragma once

#include <cstddef>

namespace Draw::MemoryReserve {

// Reserva para quando o computador recusa memória (no Windows isso acontece de verdade: ele não
// promete o que não tem). Uma falta no meio de um carimbo não pode virar exceção: ela sairia de
// dentro das threads do carimbo e encerraria o programa. Então a reserva é solta, o que estava em
// andamento termina com ela, e a interface vê que ela foi usada e libera memória com calma.
inline constexpr size_t kReserveBytes = size_t{256} * 1024 * 1024;   // um carimbo de 5000 px: ~100 MB

// Separa a reserva e a liga também ao operator new. Nada é escrito nela, então não ocupa memória
// física. Já separada, não faz nada. false = o sistema não tem nem isso para dar.
bool Arm();

// Falta memória nesta thread: solta a reserva. true = tente alocar de novo; false = já foi usada.
[[nodiscard]] bool Release() noexcept;

// A reserva foi usada e ainda não voltou.
[[nodiscard]] bool IsSpent() noexcept;

} // namespace Draw::MemoryReserve
