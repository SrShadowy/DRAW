#pragma once

#include "brush_import.hpp"

namespace Draw {

inline constexpr std::size_t kBundleMaxFileBytes = std::size_t{512} * 1024u * 1024u;

// Pacote de recursos do Krita (.bundle, SPEC-006 §6): zip com `paintoppresets/*.kpp` e
// `brushes/*`. Cada preset vira um pincel (a ponta não embutida vem de `brushes/` do próprio zip);
// pontas de `brushes/` que nenhum preset usa entram sozinhas, como um .gbr importado.
[[nodiscard]] BrushImportReport BuildBundlePresets(const QString& bundle_path, const QString& tips_dir);

} // namespace Draw
