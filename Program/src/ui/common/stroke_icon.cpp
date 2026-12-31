#include "stroke_icon.hpp"

#include "../theme/theme.hpp"
#include <QIconEngine>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace Draw {

namespace {

constexpr int kOversample = 3;   // nítido também em tela com escala

void PaintStroke(QPainter& painter, const QString& path, const QColor& ink, const QRectF& area) {
    const QString picture = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%1' "
        "stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'><path d='%2'/></svg>")
        .arg(ink.name(), path);
    QSvgRenderer(picture.toUtf8()).render(&painter, area);
}

class StrokeEngine : public QIconEngine {
public:
    explicit StrokeEngine(const QString& path) : path_(path) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        const TextColors& ink = Theme::Active().colors.text;
        PaintStroke(*painter, path_, QColor(mode == QIcon::Disabled ? ink.disabled : ink.secondary), rect);
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pixels(size);
        pixels.fill(Qt::transparent);
        QPainter painter(&pixels);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pixels;
    }
    QIconEngine* clone() const override { return new StrokeEngine(path_); }

private:
    QString path_;
};

} // namespace

QIcon StrokeIcon(const QString& path, const QColor& ink, int size) {
    QPixmap pixels(size * kOversample, size * kOversample);
    pixels.fill(Qt::transparent);
    pixels.setDevicePixelRatio(kOversample);
    QPainter painter(&pixels);
    PaintStroke(painter, path, ink, QRectF(0, 0, size, size));
    painter.end();
    return QIcon(pixels);
}

QIcon ThemedStrokeIcon(const QString& path) {
    return QIcon(new StrokeEngine(path));
}

} // namespace Draw
