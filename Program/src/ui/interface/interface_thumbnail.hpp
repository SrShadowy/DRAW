#pragma once

#include "interface_spec.hpp"
#include <QPixmap>
#include <QSize>

namespace Draw {
struct ThemeSpec;
}

namespace Draw::Zones {

// Miniatura de uma interface: as zonas nas cores de `theme`, em volta do desenho. O que se esconde
// (borda, gaveta) sai pontilhado. Sem `art`, a folha aparece em branco.
[[nodiscard]] QPixmap InterfaceThumbnail(const InterfaceSpec& spec, const ThemeSpec& theme, const QSize& size,
                                         const QPixmap& art = {});

} // namespace Draw::Zones
