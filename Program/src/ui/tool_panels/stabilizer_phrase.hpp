#pragma once

#include "../../brush/stabilizer.hpp"
#include <QString>

namespace Draw {

// O que aquele nível faz com a linha, em poucas palavras: o número sozinho não diz nada.
[[nodiscard]] QString StabilizerPhrase(StabilizerLevel level);

} // namespace Draw
