// Ícones da camada vetorial (Linework). Separado de ui_icons.cpp (teto de linhas).
// Desenhado numa grade lógica de 16×16 com coordenadas inteiras, escalada para `size`.
#include "ui_icons.hpp"
#include "../theme/live_theme.hpp"
#include <QPainter>
#include <QPainterPath>

namespace Draw {

namespace {

constexpr int kIconGrid = 16;
constexpr int kNodeHalf = 1;

} // namespace

static QIcon DrawNewLineworkLayer(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(static_cast<qreal>(size) / kIconGrid, static_cast<qreal>(size) / kIconGrid);

    // Folha, no mesmo estilo do ícone de nova camada
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 205)), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(LiveTheme::Tone(QColor(38, 42, 54)));
    p.drawRect(QRect(3, 2, 10, 12));

    // Curva vetorial com dois nós de controle (quadrados)
    QPainterPath curve;
    curve.moveTo(5, 11);
    curve.cubicTo(6, 5, 10, 11, 11, 5);
    p.setPen(QPen(LiveTheme::Tone(QColor(56, 189, 248)), 1, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawPath(curve);

    p.setPen(Qt::NoPen);
    p.setBrush(LiveTheme::Tone(QColor(250, 250, 250)));
    p.drawRect(QRect(5 - kNodeHalf, 11 - kNodeHalf, 2 * kNodeHalf + 1, 2 * kNodeHalf + 1));
    p.drawRect(QRect(11 - kNodeHalf, 5 - kNodeHalf, 2 * kNodeHalf + 1, 2 * kNodeHalf + 1));
    return QIcon(pix);
}

// O que o programa usa: desenhados na hora, com as cores do tema do momento.
QIcon UiIcons::NewLineworkLayer(int size) {
    return LiveTheme::Icon([=]() { return DrawNewLineworkLayer(size); });
}

} // namespace Draw
