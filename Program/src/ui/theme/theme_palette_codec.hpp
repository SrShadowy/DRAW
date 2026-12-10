#pragma once

#include "theme_colors.hpp"
#include <QJsonObject>
#include <QString>

namespace Draw::ThemeSchema {

/// Serializa os 5 grupos semânticos de ThemePalette para JSON.
[[nodiscard]] QJsonObject SerializePalette(const ThemePalette& palette);

/// Valida e aplica sobre base_palette os campos presentes em obj (rejeita chaves ou cores inválidas).
[[nodiscard]] bool DeserializePalette(
    const QJsonObject& obj,
    ThemePalette& out_palette,
    QString& out_error);

} // namespace Draw::ThemeSchema
