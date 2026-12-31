// Ícones das linhas de camada: olho, pasta, recorte e o que está sendo pintado. Os botões do rodapé
// ficam em ui_icons_layer_buttons.cpp.
#include "ui_icons.hpp"
#include "../theme/live_theme.hpp"
#include <QPainter>
#include <QPainterPath>

namespace Draw {

static QIcon DrawEye(bool visible, int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    if (visible) {
        QPainterPath path;
        path.moveTo(s * 0.1f, s * 0.5f);
        path.quadTo(s * 0.5f, s * 0.12f, s * 0.9f, s * 0.5f);
        path.quadTo(s * 0.5f, s * 0.88f, s * 0.1f, s * 0.5f);

        p.setPen(QPen(LiveTheme::Tone(QColor(56, 189, 248)), 1.4f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        // Íris / Pupila
        p.setPen(Qt::NoPen);
        p.setBrush(LiveTheme::Tone(QColor(56, 189, 248)));
        p.drawEllipse(QPointF(s * 0.5f, s * 0.5f), s * 0.2f, s * 0.2f);

        // Brilho especular
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(s * 0.44f, s * 0.44f), s * 0.07f, s * 0.07f);
    } else {
        // Olho fechado elegante (pálpebra curva + cílios)
        p.setPen(QPen(LiveTheme::Tone(QColor(90, 100, 120)), 1.3f, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);

        QPainterPath path;
        path.moveTo(s * 0.15f, s * 0.48f);
        path.quadTo(s * 0.5f, s * 0.72f, s * 0.85f, s * 0.48f);
        p.drawPath(path);

        // 3 cílios estilizados
        p.drawLine(QPointF(s * 0.32f, s * 0.60f), QPointF(s * 0.24f, s * 0.78f));
        p.drawLine(QPointF(s * 0.50f, s * 0.65f), QPointF(s * 0.50f, s * 0.86f));
        p.drawLine(QPointF(s * 0.68f, s * 0.60f), QPointF(s * 0.76f, s * 0.78f));
    }

    return QIcon(pix);
}

static QIcon DrawFolder(bool open, int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(QPen(LiveTheme::Tone(QColor(230, 175, 80)), 1.2f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(LiveTheme::Tone(QColor(230, 175, 80, 45)));

    QPainterPath path;
    path.moveTo(s * 0.12f, s * 0.28f);
    path.lineTo(s * 0.42f, s * 0.28f);
    path.lineTo(s * 0.54f, s * 0.40f);
    path.lineTo(s * 0.88f, s * 0.40f);
    path.lineTo(s * 0.88f, s * 0.82f);
    path.lineTo(s * 0.12f, s * 0.82f);
    path.closeSubpath();
    p.drawPath(path);

    if (open) {
        QPainterPath front;
        front.moveTo(s * 0.10f, s * 0.84f);
        front.lineTo(s * 0.22f, s * 0.52f);
        front.lineTo(s * 0.94f, s * 0.52f);
        front.lineTo(s * 0.82f, s * 0.84f);
        front.closeSubpath();
        p.setBrush(LiveTheme::Tone(QColor(245, 190, 95, 120)));
        p.drawPath(front);
    }

    return QIcon(pix);
}

static QIcon DrawChevron(bool expanded, int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(LiveTheme::Tone(QColor(160, 170, 190)), 1.5f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    float s = static_cast<float>(size);
    QPainterPath path;
    if (expanded) {
        // Seta para baixo ▼
        path.moveTo(s * 0.22f, s * 0.35f);
        path.lineTo(s * 0.50f, s * 0.68f);
        path.lineTo(s * 0.78f, s * 0.35f);
    } else {
        // Seta para a direita ▶
        path.moveTo(s * 0.35f, s * 0.22f);
        path.lineTo(s * 0.68f, s * 0.50f);
        path.lineTo(s * 0.35f, s * 0.78f);
    }
    p.drawPath(path);

    return QIcon(pix);
}

static QIcon DrawClipping(bool active, int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    if (active) {
        // Seta de recorte angular estilo SAI2
        p.setPen(QPen(LiveTheme::Tone(QColor(80, 176, 255)), 1.6f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        QPainterPath path;
        path.moveTo(s * 0.30f, s * 0.18f);
        path.lineTo(s * 0.30f, s * 0.68f);
        path.lineTo(s * 0.75f, s * 0.68f);
        p.drawPath(path);

        QPainterPath arrow;
        arrow.moveTo(s * 0.58f, s * 0.50f);
        arrow.lineTo(s * 0.78f, s * 0.68f);
        arrow.lineTo(s * 0.58f, s * 0.86f);
        p.drawPath(arrow);
    } else {
        // Ponto discreto inativo
        p.setPen(Qt::NoPen);
        p.setBrush(LiveTheme::Tone(QColor(70, 75, 90)));
        p.drawEllipse(QPointF(s * 0.5f, s * 0.5f), 1.5f, 1.5f);
    }

    return QIcon(pix);
}

static QIcon DrawBrushNib(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(Qt::NoPen);
    p.setBrush(LiveTheme::Tone(QColor(56, 189, 248)));
    p.drawEllipse(QPointF(s * 0.5f, s * 0.5f), s * 0.32f, s * 0.32f);

    return QIcon(pix);
}

static QIcon DrawPenNib(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 210)), 1.2f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(LiveTheme::Tone(QColor(38, 42, 54)));

    QPainterPath path;
    path.moveTo(s * 0.20f, s * 0.80f);
    path.lineTo(s * 0.35f, s * 0.65f);
    path.lineTo(s * 0.70f, s * 0.30f);
    path.lineTo(s * 0.80f, s * 0.20f);
    path.lineTo(s * 0.85f, s * 0.25f);
    path.lineTo(s * 0.75f, s * 0.35f);
    path.lineTo(s * 0.40f, s * 0.70f);
    path.lineTo(s * 0.25f, s * 0.85f);
    path.closeSubpath();
    p.drawPath(path);

    p.drawLine(QPointF(s * 0.20f, s * 0.80f), QPointF(s * 0.32f, s * 0.68f));
    return QIcon(pix);
}

static QIcon DrawFolderArrow(bool expanded, int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(Qt::NoPen);
    p.setBrush(LiveTheme::Tone(QColor(180, 190, 205)));

    QPainterPath path;
    if (expanded) {
        path.moveTo(s * 0.15f, s * 0.30f);
        path.lineTo(s * 0.85f, s * 0.30f);
        path.lineTo(s * 0.50f, s * 0.75f);
        path.closeSubpath();
    } else {
        path.moveTo(s * 0.30f, s * 0.15f);
        path.lineTo(s * 0.75f, s * 0.50f);
        path.lineTo(s * 0.30f, s * 0.85f);
        path.closeSubpath();
    }
    p.drawPath(path);

    return QIcon(pix);
}

// O que o programa usa: desenhados na hora, com as cores do tema do momento.
QIcon UiIcons::Eye(bool visible, int size) {
    return LiveTheme::Icon([=]() { return DrawEye(visible, size); });
}

QIcon UiIcons::Folder(bool open, int size) {
    return LiveTheme::Icon([=]() { return DrawFolder(open, size); });
}

QIcon UiIcons::Chevron(bool expanded, int size) {
    return LiveTheme::Icon([=]() { return DrawChevron(expanded, size); });
}

QIcon UiIcons::Clipping(bool active, int size) {
    return LiveTheme::Icon([=]() { return DrawClipping(active, size); });
}

QIcon UiIcons::BrushNib(int size) {
    return LiveTheme::Icon([=]() { return DrawBrushNib(size); });
}

QIcon UiIcons::PenNib(int size) {
    return LiveTheme::Icon([=]() { return DrawPenNib(size); });
}

QIcon UiIcons::FolderArrow(bool expanded, int size) {
    return LiveTheme::Icon([=]() { return DrawFolderArrow(expanded, size); });
}

} // namespace Draw
