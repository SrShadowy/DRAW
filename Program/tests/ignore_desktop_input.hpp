// Os testes da placa abrem janelas de verdade no Windows. Se outra janela pega o foco, ou o mouse da pessoa passa
// por cima sem botão, o canvas encerra o traço (é o certo); a roda e o teclado dela mexem na vista. Quem não testa isso instala este filtro no
// canvas: só chegam os eventos que o próprio teste envia (sendEvent, que não são espontâneos).
#pragma once

#include <QEvent>
#include <QObject>

namespace DrawTest {

class IgnoreDesktopInput : public QObject {
protected:
    bool eventFilter(QObject*, QEvent* event) override {
        switch (event->type()) {
            case QEvent::FocusOut:
                return true;
            case QEvent::KeyPress:
            case QEvent::KeyRelease:
            case QEvent::Wheel:
            case QEvent::MouseMove:
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease:
            case QEvent::Enter:
            case QEvent::Leave:
                return event->spontaneous();
            default:
                return false;
        }
    }
};

} // namespace DrawTest
