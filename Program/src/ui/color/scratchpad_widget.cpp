#include "scratchpad_widget.hpp"
#include <QPainter>
#include <QImage>

namespace Draw {

ScratchpadWidget::ScratchpadWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumSize(120, 80);
}

void ScratchpadWidget::Clear() noexcept {
    pad_.Clear();
    update();
}

void ScratchpadWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);

    // Desenha o buffer do scratchpad
    const uchar* data = reinterpret_cast<const uchar*>(pad_.Pixels());
    QImage img(data, pad_.Width(), pad_.Height(), QImage::Format_RGBA8888);
    painter.drawImage(rect(), img);

    // Borda clássica do SAI
    painter.setPen(QColor(80, 80, 80));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

void ScratchpadWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton) {
        // Botão direito pega a cor misturada sob o cursor (Conta-gotas)
        Vec2 pos(event->position().x() * (static_cast<double>(pad_.Width()) / width()),
                 event->position().y() * (static_cast<double>(pad_.Height()) / height()));
        Color32 sampled = pad_.SampleColor(pos);
        emit colorSampled(sampled);
        event->accept();
        return;
    }

    if (event->buttons() & Qt::LeftButton) {
        Vec2 pos(event->position().x() * (static_cast<double>(pad_.Width()) / width()),
                 event->position().y() * (static_cast<double>(pad_.Height()) / height()));
        pad_.PaintDab(pos, 10.0, active_color_, 0.8);
        update();
        event->accept();
    }
}

void ScratchpadWidget::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton) {
        Vec2 pos(event->position().x() * (static_cast<double>(pad_.Width()) / width()),
                 event->position().y() * (static_cast<double>(pad_.Height()) / height()));
        pad_.PaintDab(pos, 10.0, active_color_, 0.8);
        update();
        event->accept();
    }
}

} // namespace Draw
