#pragma once

#include "../theme.hpp"
#include <QString>

class QWidget;

namespace Draw::ThemeProject::CoopTheme {

/// Estilo das janelas e do painel do Draw Coop. O papel de cada peça vem da propriedade `role` (e
/// `chosen`, na opção marcada), definida no formulário .ui.
[[nodiscard]] QString BuildStyle(const ThemeSpec& spec = Theme::Active());

/// Aplica o estilo a uma janela ou painel do Coop.
void Apply(QWidget* widget, const ThemeSpec& spec = Theme::Active());

/// Muda o papel ("hint", "good", "warn", "bad"...) e redesenha com as cores dele.
void SetRole(QWidget* widget, const char* role);

/// Marca ou desmarca o quadro de uma opção.
void SetChosen(QWidget* frame, bool chosen);

/// A cor do texto de um papel, para ícones que acompanham o texto.
[[nodiscard]] QColor RoleColor(const char* role, const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::CoopTheme
