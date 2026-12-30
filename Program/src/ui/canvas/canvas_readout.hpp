#pragma once

#include <QPoint>
#include <QSize>
#include <QString>

class QPainter;

namespace Draw {

inline constexpr int kReadoutGapPx = 8;   // entre o que é medido e o texto

// Etiqueta de medida ao vivo no canvas, em coordenadas de tela: centrada em x e abaixo de `top_center`,
// encostando na borda da vista em vez de sair dela.
void DrawReadoutLabel(QPainter& painter, QPoint top_center, QSize view_size, const QString& text);

} // namespace Draw
