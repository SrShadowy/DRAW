#pragma once

#include "../theme.hpp"
#include <QDialog>
#include <QString>

namespace Draw::ThemeProject::AboutModalTheme {

/// Constrói o estilo base para AboutDialog (Sobre o Programa, Sumi e Créditos).
[[nodiscard]] QString BuildDialogStyle(const ThemeSpec& spec = Theme::Active());

/// Aplica o estilo base ao diálogo AboutDialog.
void Apply(QDialog* dialog, const ThemeSpec& spec = Theme::Active());

/// Estilo do título principal do modal (16px por padrão).
[[nodiscard]] QString TitleLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do nome em destaque da mascote Sumi (20px por padrão).
[[nodiscard]] QString HeroNameLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do subtítulo secundário (cor secundária de acento).
[[nodiscard]] QString SubtitleLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do rótulo de versão e plataforma.
[[nodiscard]] QString VersionLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do corpo descritivo padrão.
[[nodiscard]] QString BodyLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da biografia da mascote Sumi.
[[nodiscard]] QString BioLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do texto de créditos com espaçamento compacto.
[[nodiscard]] QString CreditsLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do quadro de preview de arte da mascote.
[[nodiscard]] QString PreviewFrameStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo dos botões compactos de navegação de artes.
[[nodiscard]] QString NavButtonStyle(const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::AboutModalTheme
