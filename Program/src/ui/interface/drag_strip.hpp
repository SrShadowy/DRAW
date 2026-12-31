#pragma once

#include <QPoint>
#include <QWidget>

namespace Draw::Zones {

inline constexpr int kDragStripPx = 6;

// A beirada que se puxa para mudar um tamanho. Avisa quanto andou desde o começo do gesto.
class DragStrip : public QWidget {
    Q_OBJECT

public:
    // Horizontal: anda para os lados (largura). Vertical: para cima e para baixo (altura).
    DragStrip(Qt::Orientation moves, QWidget* parent);

signals:
    void started();
    void dragged(int delta);
    void finished();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    Qt::Orientation moves_;
    QPoint start_;
    bool active_ = false;
};

} // namespace Draw::Zones
