#pragma once

// Do tema escolhido na interface (um pronto + destaque + medidas) para o ThemeSpec completo do DRAW.
// O Criador mostra; o DRAW usa quando a pessoa liga as cores da interface (interface_colors.hpp).

#include "interface_spec.hpp"
#include "../theme/theme_spec.hpp"
#include <QColor>
#include <vector>

namespace Draw::Zones {

struct ThemePreset {
    const char* key;
    const char* name;
    bool light;
    QColor background;   // vazio = as cores do Soft Graphite como estão
    QColor accent;
};

[[nodiscard]] const std::vector<ThemePreset>& ThemePresetList();
// O primeiro da lista quando a chave não existe.
[[nodiscard]] const ThemePreset& FindPreset(const QString& key);
[[nodiscard]] Draw::ThemeSpec BuildTheme(const ThemeChoice& choice);

// Contraste WCAG entre duas cores (1 a 21).
[[nodiscard]] double Contrast(const QColor& a, const QColor& b);

struct WeakText {
    QString where;
    double contrast = 0;
};
// Textos abaixo do mínimo confortável de leitura.
[[nodiscard]] std::vector<WeakText> FindWeakText(const Draw::ThemeSpec& theme);

} // namespace Draw::Zones
