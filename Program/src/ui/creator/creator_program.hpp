#pragma once

#include <QStringList>

namespace Draw::Creator {

// O DRAW foi aberto como Criador de interface (--criador)?
[[nodiscard]] bool Asked(const QStringList& arguments);
// Roda o Criador até fechar. Pede a QApplication pronta e nada mais: ajustes, recuperação e log ficam
// numa pasta só dele, para não disputar os do DRAW que está aberto.
[[nodiscard]] int Run(const QStringList& arguments);

} // namespace Draw::Creator
