#pragma once

#include "../theme.hpp"
#include <QDialog>
#include <QString>

namespace Draw::ThemeProject::BrushSettingsModalTheme {

/// Estilo base do diálogo de configuração de pincel.
[[nodiscard]] QString BuildDialogStyle(const ThemeSpec& spec = Theme::Active());

/// Aplica o estilo base ao diálogo BrushSettingsDialog.
void Apply(QDialog* dialog, const ThemeSpec& spec = Theme::Active());

/// Estilo da moldura de preview da ponta/carimbo.
[[nodiscard]] QString TipPreviewStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do rótulo descritivo da ponta do pincel.
[[nodiscard]] QString TipInfoLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de importação de ponta (ação primária).
[[nodiscard]] QString ImportButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de restaurar padrão circular.
[[nodiscard]] QString ResetTipButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de limpar a área de teste.
[[nodiscard]] QString ClearTestButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de salvar pincel (confirmação/sucesso).
[[nodiscard]] QString OkButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão cancelar do diálogo de pincel.
[[nodiscard]] QString CancelButtonStyle(const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::BrushSettingsModalTheme
