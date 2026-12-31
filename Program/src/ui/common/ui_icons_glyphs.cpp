// Ícones que antes eram caracteres de fonte ("⇄", "⧉", "▲"): desenhados aqui para não depender
// de a fonte do sistema ter o glifo. Coordenadas inteiras numa malha fixa, escalada para o tamanho.
#include "ui_icons.hpp"
#include "../theme/live_theme.hpp"
#include <QPainter>
#include <QPolygon>

namespace Draw {

namespace {

constexpr int kGrid = 16;
constexpr int kGridCenter = kGrid / 2;
constexpr int kStrokeTenths = 13;   // espessura do traço em décimos de unidade da malha
constexpr int kTenthsPerUnit = 10;
constexpr int kQuarterTurnDeg = 90;
constexpr int kQtAngleUnits = 16;   // o QPainter mede arcos em 1/16 de grau
const QColor kGlyphColor(180, 190, 205);   // no tema escuro

template <typename DrawFn>
QIcon PaintOnGrid(int size, DrawFn&& draw, const QColor& color = LiveTheme::Tone(kGlyphColor)) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal scale = static_cast<qreal>(size) / kGrid;
    p.scale(scale, scale);
    const qreal stroke = static_cast<qreal>(kStrokeTenths) / kTenthsPerUnit;
    p.setPen(QPen(color, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    draw(p);
    return QIcon(pix);
}

// Quartos de volta a partir de "para cima".
int QuarterTurns(Qt::ArrowType direction) noexcept {
    switch (direction) {
        case Qt::RightArrow: return 1;
        case Qt::DownArrow:  return 2;
        case Qt::LeftArrow:  return 3;
        default:             return 0;
    }
}

} // namespace

static QIcon DrawSwap(int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        // Seta para a direita em cima, para a esquerda embaixo.
        p.drawLine(3, 6, 13, 6);
        p.drawPolyline(QPolygon({QPoint(10, 3), QPoint(13, 6), QPoint(10, 9)}));
        p.drawLine(13, 11, 3, 11);
        p.drawPolyline(QPolygon({QPoint(6, 8), QPoint(3, 11), QPoint(6, 14)}));
    });
}

static QIcon DrawDetach(int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        // Quadrado da frente inteiro; do de trás, só a parte que aparece.
        p.drawRect(3, 6, 7, 7);
        p.drawPolyline(QPolygon({QPoint(6, 6), QPoint(6, 3), QPoint(13, 3), QPoint(13, 10), QPoint(10, 10)}));
    });
}

static QIcon DrawClose(int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        p.drawLine(4, 4, 12, 12);
        p.drawLine(12, 4, 4, 12);
    });
}

static QIcon DrawTriangle(Qt::ArrowType direction, int size) {
    return PaintOnGrid(size, [direction](QPainter& p) {
        p.translate(kGridCenter, kGridCenter);
        p.rotate(QuarterTurns(direction) * kQuarterTurnDeg);
        p.translate(-kGridCenter, -kGridCenter);
        p.setPen(Qt::NoPen);
        p.setBrush(LiveTheme::Tone(kGlyphColor));
        p.drawPolygon(QPolygon({QPoint(8, 4), QPoint(13, 11), QPoint(3, 11)}));
    });
}

QIcon UiIcons::Flip(Qt::Orientation orientation, const QColor& color, int size) {
    return PaintOnGrid(size, [orientation, &color](QPainter& p) {
        if (orientation == Qt::Vertical) {
            p.translate(0, kGrid);
            p.rotate(-kQuarterTurnDeg);
        }
        // O eixo no meio; um lado cheio e o outro só no contorno.
        p.drawLine(8, 2, 8, 14);
        p.drawPolygon(QPolygon({QPoint(11, 5), QPoint(11, 12), QPoint(14, 12)}));
        p.setBrush(color);
        p.drawPolygon(QPolygon({QPoint(5, 5), QPoint(5, 12), QPoint(2, 12)}));
    }, color);
}

QIcon UiIcons::QuarterTurn(bool clockwise, const QColor& color, int size) {
    return PaintOnGrid(size, [clockwise](QPainter& p) {
        if (!clockwise) {
            p.translate(kGrid, 0);
            p.scale(-1, 1);
        }
        // Três quartos de volta, com a seta chegando embaixo à direita.
        p.drawArc(3, 3, 10, 10, 0, 3 * kQuarterTurnDeg * kQtAngleUnits);
        p.drawPolyline(QPolygon({QPoint(10, 6), QPoint(13, 9), QPoint(15, 6)}));
    }, color);
}

QIcon UiIcons::Check(const QColor& color, int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        p.drawPolyline(QPolygon({QPoint(3, 9), QPoint(6, 12), QPoint(13, 4)}));
    }, color);
}

QIcon UiIcons::Lock(const QColor& color, int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        p.drawRoundedRect(3, 7, 10, 7, 1, 1);
        p.drawArc(5, 2, 6, 8, 0, 2 * kQuarterTurnDeg * kQtAngleUnits);
        p.drawLine(5, 6, 5, 7);
        p.drawLine(11, 6, 11, 7);
    }, color);
}

QIcon UiIcons::LockOpen(const QColor& color, int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        p.drawRoundedRect(3, 7, 10, 7, 1, 1);
        p.drawArc(5, 1, 6, 8, 0, 2 * kQuarterTurnDeg * kQtAngleUnits);   // a alça só presa do lado esquerdo
        p.drawLine(5, 5, 5, 7);
    }, color);
}

QIcon UiIcons::Blocked(const QColor& color, int size) {
    return PaintOnGrid(size, [](QPainter& p) {
        p.drawEllipse(3, 3, 10, 10);
        p.drawLine(5, 5, 11, 11);
    }, color);
}

// O que o programa usa: desenhados na hora, com as cores do tema do momento.
QIcon UiIcons::Swap(int size) {
    return LiveTheme::Icon([=]() { return DrawSwap(size); });
}

QIcon UiIcons::Detach(int size) {
    return LiveTheme::Icon([=]() { return DrawDetach(size); });
}

QIcon UiIcons::Close(int size) {
    return LiveTheme::Icon([=]() { return DrawClose(size); });
}

QIcon UiIcons::Triangle(Qt::ArrowType direction, int size) {
    return LiveTheme::Icon([=]() { return DrawTriangle(direction, size); });
}

} // namespace Draw
