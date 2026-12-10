#pragma once

#include "theme_metrics.hpp"
#include <QJsonObject>
#include <QString>

namespace Draw::ThemeSchema {

/// Serializa os grupos exclusivos de projeto (list, modal, panel) para dentro de out_obj.
void SerializeProjectMetrics(const ThemeMetrics& metrics, QJsonObject& out_obj);

/// Valida e aplica os grupos exclusivos de projeto presentes em obj sobre out_metrics.
[[nodiscard]] bool DeserializeProjectMetrics(
    const QJsonObject& obj,
    ThemeMetrics& out_metrics,
    QString& out_error);

} // namespace Draw::ThemeSchema
