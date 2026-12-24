#pragma once

#include "../common/ui_text.hpp"

namespace Draw {

// Documento que nunca foi salvo: "Sem título-N.draw", no idioma da interface.
[[nodiscard]] inline QString UntitledTitle(size_t number) {
    return UiText::tr("Sem título") + QStringLiteral("-%1.draw").arg(number);
}

[[nodiscard]] inline bool IsUntitledTitle(const QString& title) {
    return title.startsWith(UiText::tr("Sem título"));
}

} // namespace Draw
