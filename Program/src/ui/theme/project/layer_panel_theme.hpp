#pragma once

#include "../theme.hpp"
#include <QColor>
#include <QString>

namespace Draw::ThemeProject::LayerPanelTheme {

/// Estilo do título do painel de camadas.
[[nodiscard]] QString PanelTitleStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da barra de busca do painel de camadas.
[[nodiscard]] QString SearchInputStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da lista principal de camadas.
[[nodiscard]] QString LayerListStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da linha de camada (ativa, selecionada ou padrão, para pasta ou raster).
[[nodiscard]] QString RowStyle(bool is_active,
                               bool is_selected,
                               bool is_folder,
                               const ThemeSpec& spec = Theme::Active());

/// Visual limpo das interfaces por zonas (layer_panel_clean_theme.cpp): linha e lista sem moldura.
[[nodiscard]] QString CleanRowStyle(bool is_active, bool is_selected, const ThemeSpec& spec = Theme::Active());
[[nodiscard]] QString CleanListStyle(const ThemeSpec& spec = Theme::Active());

/// Botão que fica marcado (travas da camada) ou que abre o menu de um efeito, no visual limpo.
[[nodiscard]] QString ChipButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da etiqueta lateral de cor de uma camada.
[[nodiscard]] QString ColorTagStyle(const QString& color_hex,
                                    const ThemeSpec& spec = Theme::Active());

/// Estilo dos botões compactos de visibilidade e caneta na linha de camada.
[[nodiscard]] QString MiniIconButtonStyle(bool accent_hover,
                                          const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de expandir/recolher pasta.
[[nodiscard]] QString FoldButtonStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão de máscara de recorte na linha.
[[nodiscard]] QString ClipButtonStyle();

/// Estilo da moldura da miniatura da camada.
[[nodiscard]] QString ThumbnailStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do nome da camada.
[[nodiscard]] QString LayerNameStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo base do subtítulo (modo e opacidade) da camada.
[[nodiscard]] QString LayerSubtitleStyle(const ThemeSpec& spec = Theme::Active());

/// HTML formatado do subtítulo de camada (pasta, raster e recorte).
[[nodiscard]] QString LayerSubtitleHtml(const QString& mode_str,
                                        int opacity_pct,
                                        bool is_folder,
                                        bool is_clipping,
                                        const ThemeSpec& spec = Theme::Active());

/// Estilo do menu de contexto do painel de camadas.
[[nodiscard]] QString ContextMenuStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo da caixa de combinação de modo de mesclagem na barra de propriedades.
[[nodiscard]] QString BlendComboStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do rótulo "Opac:" na barra de propriedades.
[[nodiscard]] QString OpacityLabelStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do valor percentual de opacidade.
[[nodiscard]] QString OpacityValueStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do checkbox "Travar Alfa".
[[nodiscard]] QString LockAlphaCheckStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do checkbox "Corte".
[[nodiscard]] QString ClippingCheckStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo do botão toggle "Cor da Camada".
[[nodiscard]] QString LayerColorToggleStyle(const ThemeSpec& spec = Theme::Active());

/// Estilo dos swatches de cor principal/secundária da camada.
[[nodiscard]] QString ColorSwatchStyle(const QColor& color,
                                       const ThemeSpec& spec = Theme::Active());

} // namespace Draw::ThemeProject::LayerPanelTheme
