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

static QIcon DrawNewLayer(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 205)), 1.2f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(LiveTheme::Tone(QColor(38, 42, 54)));

    // Folha de documento com dobra superior direita
    QPainterPath path;
    path.moveTo(s * 0.20f, s * 0.15f);
    path.lineTo(s * 0.62f, s * 0.15f);
    path.lineTo(s * 0.82f, s * 0.35f);
    path.lineTo(s * 0.82f, s * 0.85f);
    path.lineTo(s * 0.20f, s * 0.85f);
    path.closeSubpath();
    p.drawPath(path);

    // Dobra da página
    QPainterPath fold;
    fold.moveTo(s * 0.62f, s * 0.15f);
    fold.lineTo(s * 0.62f, s * 0.35f);
    fold.lineTo(s * 0.82f, s * 0.35f);
    p.drawPath(fold);

    // Sinal de adição (+) em destaque ciano
    p.setPen(QPen(LiveTheme::Tone(QColor(56, 189, 248)), 1.6f, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(s * 0.36f, s * 0.58f), QPointF(s * 0.66f, s * 0.58f));
    p.drawLine(QPointF(s * 0.51f, s * 0.43f), QPointF(s * 0.51f, s * 0.73f));

    return QIcon(pix);
}

static QIcon DrawNewFolder(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(QPen(LiveTheme::Tone(QColor(230, 175, 80)), 1.2f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(LiveTheme::Tone(QColor(45, 40, 30)));

    QPainterPath path;
    path.moveTo(s * 0.14f, s * 0.28f);
    path.lineTo(s * 0.42f, s * 0.28f);
    path.lineTo(s * 0.54f, s * 0.40f);
    path.lineTo(s * 0.86f, s * 0.40f);
    path.lineTo(s * 0.86f, s * 0.82f);
    path.lineTo(s * 0.14f, s * 0.82f);
    path.closeSubpath();
    p.drawPath(path);

    // Sinal de adição (+) dourado
    p.setPen(QPen(LiveTheme::Tone(QColor(250, 204, 21)), 1.6f, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(s * 0.35f, s * 0.61f), QPointF(s * 0.65f, s * 0.61f));
    p.drawLine(QPointF(s * 0.50f, s * 0.46f), QPointF(s * 0.50f, s * 0.76f));

    return QIcon(pix);
}

static QIcon DrawGroupToggle(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 205)), 1.3f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    // Duas setas horizontais bidirecionais
    // Seta para a direita ->
    p.drawLine(QPointF(s * 0.22f, s * 0.38f), QPointF(s * 0.78f, s * 0.38f));
    p.drawLine(QPointF(s * 0.62f, s * 0.24f), QPointF(s * 0.78f, s * 0.38f));
    p.drawLine(QPointF(s * 0.62f, s * 0.52f), QPointF(s * 0.78f, s * 0.38f));

    // Seta para a esquerda <-
    p.drawLine(QPointF(s * 0.78f, s * 0.66f), QPointF(s * 0.22f, s * 0.66f));
    p.drawLine(QPointF(s * 0.38f, s * 0.52f), QPointF(s * 0.22f, s * 0.66f));
    p.drawLine(QPointF(s * 0.38f, s * 0.80f), QPointF(s * 0.22f, s * 0.66f));

    return QIcon(pix);
}

static QIcon DrawArrowUp(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 205)), 1.5f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    float s = static_cast<float>(size);
    QPainterPath path;
    path.moveTo(s * 0.25f, s * 0.62f);
    path.lineTo(s * 0.50f, s * 0.32f);
    path.lineTo(s * 0.75f, s * 0.62f);
    p.drawPath(path);

    return QIcon(pix);
}

static QIcon DrawArrowDown(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 205)), 1.5f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    float s = static_cast<float>(size);
    QPainterPath path;
    path.moveTo(s * 0.25f, s * 0.38f);
    path.lineTo(s * 0.50f, s * 0.68f);
    path.lineTo(s * 0.75f, s * 0.38f);
    p.drawPath(path);

    return QIcon(pix);
}

static QIcon DrawMergeDown(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    float s = static_cast<float>(size);
    p.setPen(QPen(LiveTheme::Tone(QColor(180, 190, 205)), 1.3f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    // Barra da camada superior e inferior
    p.drawLine(QPointF(s * 0.20f, s * 0.22f), QPointF(s * 0.80f, s * 0.22f));
    p.drawLine(QPointF(s * 0.20f, s * 0.82f), QPointF(s * 0.80f, s * 0.82f));

    // Seta central apontando para baixo
    p.drawLine(QPointF(s * 0.50f, s * 0.30f), QPointF(s * 0.50f, s * 0.74f));
    p.drawLine(QPointF(s * 0.34f, s * 0.58f), QPointF(s * 0.50f, s * 0.74f));
    p.drawLine(QPointF(s * 0.66f, s * 0.58f), QPointF(s * 0.50f, s * 0.74f));

    return QIcon(pix);
}

static QIcon DrawTrash(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(LiveTheme::Tone(QColor(239, 68, 68)), 1.3f, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    float s = static_cast<float>(size);

    // Alça e tampa da lixeira
    p.drawLine(QPointF(s * 0.38f, s * 0.18f), QPointF(s * 0.62f, s * 0.18f));
    p.drawLine(QPointF(s * 0.18f, s * 0.28f), QPointF(s * 0.82f, s * 0.28f));

    // Corpo da lixeira
    QPainterPath body;
    body.moveTo(s * 0.26f, s * 0.32f);
    body.lineTo(s * 0.31f, s * 0.84f);
    body.lineTo(s * 0.69f, s * 0.84f);
    body.lineTo(s * 0.74f, s * 0.32f);
    p.drawPath(body);

    // Linhas internas verticais
    p.drawLine(QPointF(s * 0.44f, s * 0.42f), QPointF(s * 0.44f, s * 0.74f));
    p.drawLine(QPointF(s * 0.56f, s * 0.42f), QPointF(s * 0.56f, s * 0.74f));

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

QIcon UiIcons::NewLayer(int size) {
    return LiveTheme::Icon([=]() { return DrawNewLayer(size); });
}

QIcon UiIcons::NewFolder(int size) {
    return LiveTheme::Icon([=]() { return DrawNewFolder(size); });
}

QIcon UiIcons::GroupToggle(int size) {
    return LiveTheme::Icon([=]() { return DrawGroupToggle(size); });
}

QIcon UiIcons::ArrowUp(int size) {
    return LiveTheme::Icon([=]() { return DrawArrowUp(size); });
}

QIcon UiIcons::ArrowDown(int size) {
    return LiveTheme::Icon([=]() { return DrawArrowDown(size); });
}

QIcon UiIcons::MergeDown(int size) {
    return LiveTheme::Icon([=]() { return DrawMergeDown(size); });
}

QIcon UiIcons::Trash(int size) {
    return LiveTheme::Icon([=]() { return DrawTrash(size); });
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
