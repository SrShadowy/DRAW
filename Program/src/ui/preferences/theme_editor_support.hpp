#pragma once

#include "../theme/theme_spec.hpp"
#include <QColor>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

class QToolButton;

namespace Draw::ThemeEditorSupport {

// F16 — auxiliares do editor de tema (separados da pagina pelo teto de linhas G5).

// Nome exibido dos grupos do .theme ("surface" -> "Superfícies"); chave desconhecida volta crua.
[[nodiscard]] QString GroupLabel(const QString& key);

// O .theme aceita #RGB/#RRGGBB/#AARRGGBB, rgb(), rgba() com alfa 0..255 e "transparent".
[[nodiscard]] QColor ParseThemeColor(const QString& text);
// Hex quando opaca; rgba(r, g, b, a) quando tem alfa ou quando o campo ja era rgba.
[[nodiscard]] QString FormatThemeColor(const QColor& color, bool keep_rgba);
// Pinta a amostra ao lado do campo de cor.
void UpdateSwatch(QToolButton* swatch, const QString& text);

// Navegacao por caminho JSON ("colors.surface.window" separado em chaves).
[[nodiscard]] QJsonValue ValueAt(const QJsonObject& root, const QStringList& keys);
void SetValueAt(QJsonObject& object, const QStringList& keys, int depth, const QJsonValue& value);

// Campo double do esquema (tabelas do codec de metricas, nao o valor no JSON).
[[nodiscard]] bool IsDecimalPath(const QString& path);
[[nodiscard]] QJsonObject SpecToJson(const ThemeSpec& spec);

} // namespace Draw::ThemeEditorSupport
