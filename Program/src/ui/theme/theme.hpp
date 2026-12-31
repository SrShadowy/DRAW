#pragma once

#include "theme_spec.hpp"
#include <QString>
#include <QWidget>

namespace Draw {

/// Fachada central do sistema de temas do DRAW.
/// Gerencia o ThemeSpec ativo (cores + tamanhos/espaçamentos) e aplica QSS.
class Theme {
public:
    /// Retorna a especificação ativa (cores e métricas editáveis).
    [[nodiscard]] static const ThemeSpec& Active();

    /// Atualiza o tema ativo em memória para futuras aplicações e reaplicações.
    static void SetActive(const ThemeSpec& spec);

    /// Muda a cada troca de tema: quem guarda um desenho pronto compara para saber se ainda vale.
    [[nodiscard]] static quint64 Revision();

    /// Restaura a especificação padrão "INK - Soft Graphite".
    static void ResetDefault();

    /// Constrói a folha de estilos geral a partir de uma especificação explícita.
    [[nodiscard]] static QString BuildStyleSheet(const ThemeSpec& spec);

    /// Retorna a folha de estilos completa do tema ativo atual.
    [[nodiscard]] static QString InkStyleSheet();

    /// Aplica o tema ativo a uma janela ou widget.
    static void Apply(QWidget* widget);

    /// Aplica uma especificação explícita a uma janela ou widget.
    static void Apply(QWidget* widget, const ThemeSpec& spec);

    /// Reaplica o tema ativo em todas as janelas abertas e avisa quem se pinta por conta própria.
    static void ApplyToOpenApplication();
};

} // namespace Draw
