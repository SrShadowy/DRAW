#pragma once

#include <QElapsedTimer>
#include <QPointF>
#include <QWidget>

namespace Draw {

// Um pedaço clicável por cima do canvas. Mouse e caneta chegam iguais aos métodos de baixo: sem isto o
// toque da caneta passaria direto para o canvas e viraria traço. O que não é o botão principal (andar
// com o do meio, girar a roda) continua indo para o canvas. Posições na tela inteira (globais).
class DeskPointer : public QWidget {
public:
    explicit DeskPointer(QWidget* parent);

protected:
    // Falso deixa o toque seguir para o canvas.
    virtual bool Press(const QPointF& global, Qt::KeyboardModifiers modifiers) = 0;
    virtual void Move(const QPointF& global, Qt::KeyboardModifiers modifiers) = 0;
    virtual void Release(const QPointF& global) = 0;
    virtual void DoubleClick(const QPointF&) {}
    virtual void Hover(const QPointF&) {}

    void mousePressEvent(QMouseEvent* event) final;
    void mouseMoveEvent(QMouseEvent* event) final;
    void mouseReleaseEvent(QMouseEvent* event) final;
    void mouseDoubleClickEvent(QMouseEvent* event) final;
    void tabletEvent(QTabletEvent* event) final;

private:
    bool pressed_ = false;
    bool tablet_seen_ = false;
    QElapsedTimer pen_down_;   // o Qt não junta dois toques de caneta num clique duplo
    QPointF pen_at_;
};

} // namespace Draw
