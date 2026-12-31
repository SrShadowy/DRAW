#include "piece_icons.hpp"

#include "../theme/theme.hpp"
#include "interface_spec.hpp"
#include <QEvent>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace Draw::Zones {

namespace {

constexpr int kOversample = 3;   // nítido também em tela com escala

// Traços numa caixa de 24 × 24.
const QHash<QString, QString>& Strokes() {
    static const QHash<QString, QString> all{
        {"menu", "M4 7h16M4 12h16M4 17h16"},
        {"menub", "M4 7h16M4 12h16M4 17h16"},
        {"abas", "M3 8h7l2-3h9v14H3z"},
        {"novo", "M12 5v14M5 12h14"},
        {"tema", "M12 4a8 8 0 1 0 0 16zM12 4a8 8 0 0 1 0 16"},
        {"press", "M3 19c6 0 5-13 18-14M3 19h18"},
        {"simet", "M12 3v18M9 7l-6 10h6zM15 7l6 10h-6z"},
        {"guia", "M4 18C8 6 14 20 20 6M2 16h4v4H2zM18 4h4v4h-4z"},
        {"rapida", "M3 8h18v8H3zM7 12h2M12 12h5"},
        {"interface", "M3 5h18v14H3zM9 5v14M9 11h12"},
        {"desf", "M9 7l-5 5 5 5M4 12h11a4 4 0 0 1 0 8"},
        {"refazer", "M15 7l5 5-5 5M20 12H9a4 4 0 0 0 0 8"},
        {"imers", "M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5"},
        {"status", "M3 18h18M5 14h4M12 14h7"},
        {"tools", "M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z"},
        {"vista", "M10 4a6 6 0 1 0 0 12 6 6 0 0 0 0-12zM15 15l5 5"},
        {"girar-esq", "M4 12a8 8 0 1 0 2.5-5.8L4 8.5M4 4v4.5h4.5"},
        {"girar-dir", "M20 12a8 8 0 1 1-2.5-5.8L20 8.5M20 4v4.5h-4.5"},
        {"virar", "M12 3v18M9 7L4 17h5zM15 7l5 10h-5z"},
        {"tam", "M3 12h18M9 8v8"},
        {"opa", "M3 12h18M16 8v8"},
        {"suav", "M3 15c4-8 7 6 11-2s5-3 7-3"},
        {"ferr", "M4 8h10M18 8h2M4 16h2M10 16h10M16 6v4M8 14v4"},
        {"pinc", "M12 4l2.4 5.2 5.6.6-4.2 3.8 1.2 5.6-5-2.9-5 2.9 1.2-5.6L4 9.8l5.6-.6z"},
        {"atual", "M3 6h18v12H3zM6 13c2-4 4 2 6-1M15 11l2 2 2-2"},
        {"alfinete", "M9 4h6l-1 6 3 3H7l3-3zM12 13v7"},
        {"abrir", "M7 10l5 5 5-5"},
        {"esp", "M4 8v8M20 8v8M7 12h10"},
        {"pinceis", "M4 20c3 0 5-1 5-4l9-10 2 2-10 9c-1 3-3 3-6 3z"},
        {"estab", "M3 15c4-8 7 6 11-2s5-3 7-3"},
        {"basico", "M4 7h9M17 7h3M4 17h3M11 17h9M15 4.5v5M9 14.5v5"},
        {"mais", "M4 6h16M4 12h16M4 18h16M8 4v4M16 10v4M11 16v4"},
        {"cor", "M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z"},
        {"camadas", "M12 4l9 5-9 5-9-5zM3 14l9 5 9-5"},
        {"hist", "M4 12a8 8 0 1 0 2.5-5.8L4 8.5M4 4v4.5h4.5M12 8v4.5l3 2"},
        {"rasc", "M4 17c3-9 6-9 6-3s3 5 5-1 3-5 5-5"},
        {"naveg", "M4 5h16v14H4zM8 9h6v5H8z"},
        {"recentes", "M4 4h7v7H4zM13 4h7v7h-7zM4 13h7v7H4zM13 13h7v7h-7z"},
        {"tirar", "M6 6l12 12M18 6L6 18"},
    };
    return all;
}

} // namespace

QIcon PieceIcon(const QString& name, const QColor& ink, int size) {
    const auto stroke = Strokes().constFind(IsSpacer(name) ? QStringLiteral("esp") : name);
    if (stroke == Strokes().constEnd()) {
        return {};
    }
    const QString picture = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%1' "
        "stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'><path d='%2'/></svg>")
        .arg(ink.name(), *stroke);
    QSvgRenderer renderer(picture.toUtf8());
    QPixmap pixels(size * kOversample, size * kOversample);
    pixels.fill(Qt::transparent);
    pixels.setDevicePixelRatio(kOversample);
    QPainter painter(&pixels);
    renderer.render(&painter, QRectF(0, 0, size, size));
    painter.end();
    return QIcon(pixels);
}

PieceButton::PieceButton(const QString& icon, const QString& text, const QString& hint, QWidget* parent)
    : QToolButton(parent), icon_(icon) {
    setProperty("zoneButton", true);
    setText(text);
    setToolTip(hint);
    setAccessibleName(text.isEmpty() ? hint : text);
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);   // o teclado continua no desenho
    setIconSize(QSize(kPieceIconPx, kPieceIconPx));
    setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    Paint();
}

void PieceButton::changeEvent(QEvent* event) {
    QToolButton::changeEvent(event);
    if (event->type() == QEvent::StyleChange) {
        Paint();
    }
}

void PieceButton::Paint() {
    setIcon(PieceIcon(icon_, QColor(Theme::Active().colors.text.primary)));
}

} // namespace Draw::Zones
