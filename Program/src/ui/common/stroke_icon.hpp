#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

namespace Draw {

// Ícone de traço único na cor pedida. `path` é o caminho SVG numa caixa de 24 × 24.
[[nodiscard]] QIcon StrokeIcon(const QString& path, const QColor& ink, int size);

// O mesmo, na cor do texto secundário do tema do momento e sem guardar imagem: traça a cada pintura. Para
// o que aparece de vez em quando (menus), onde dezenas de imagens guardadas pesariam à toa.
[[nodiscard]] QIcon ThemedStrokeIcon(const QString& path);

} // namespace Draw
