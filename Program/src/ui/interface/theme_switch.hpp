#pragma once

// O botão de claro e escuro. Cada lado lembra o tema que a pessoa usava nele: ir ao claro e voltar
// devolve o escuro dela, e não o de fábrica.

#include "../theme/theme_spec.hpp"
#include <QString>

class QToolButton;
class QWidget;

namespace Draw::Zones {

// Troca o que está na tela pelo tema do outro lado e grava como o tema da pessoa. Sem conseguir
// guardar o atual, não troca nada.
[[nodiscard]] bool SwitchLightDark(QString* error = nullptr);
[[nodiscard]] QToolButton* MakeThemeButton(QWidget* parent);

} // namespace Draw::Zones
