#pragma once

namespace Draw {

struct ThemeSpec;

namespace AppPalette {

// As cores que o Qt usa onde a folha de estilos não chega (abas, listas e botões de rolar dos diálogos).
// Sem isto elas vêm do sistema: um diálogo claro com abas escuras, ou o contrário.
// O Soft Graphite continua com as do sistema, como sempre foi.
void ApplyToApplication(const ThemeSpec& spec);

} // namespace AppPalette

} // namespace Draw
