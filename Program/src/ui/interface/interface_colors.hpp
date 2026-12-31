#pragma once

// As cores da interface no DRAW, quando a pessoa liga "usar também as cores da interface". O tema dela
// (draw.theme, das Preferências) fica guardado à parte e volta inteiro ao desligar.

#include "../theme/theme_spec.hpp"
#include "interface_spec.hpp"

namespace Draw::Zones {

// O tema da pessoa: o ativo, ou o que está esperando atrás das cores da interface.
[[nodiscard]] ThemeSpec OwnTheme();
// Ela mudou o tema dela enquanto as cores da interface estavam (ou estão) na tela.
void KeepOwnTheme(const ThemeSpec& theme);
// Ela escolheu um tema de propósito: as cores da interface saem da frente e a opção se desliga.
void ChooseOwnTheme(const ThemeSpec& theme);

// Pinta o programa com as cores da interface pedida, ou com o tema da pessoa se a opção está
// desligada ou o pedido é vazio (painéis). Sem mudança, não faz nada.
void ApplyColorsOf(const QString& request);
void ApplyColorsOf(const InterfaceSpec& spec);

} // namespace Draw::Zones
