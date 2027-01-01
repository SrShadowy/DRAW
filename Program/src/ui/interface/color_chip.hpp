#pragma once

#include <QAbstractButton>
#include <QFrame>
#include <QPointer>

namespace Draw {
class ColorWheelWidget;
}

namespace Draw::Zones {

// A bolinha da cor em uso, no pé das ferramentas. O clique abre uma roda ali do lado, para trocar a cor
// com o painel Cor fechado ou escondido.
class ColorChip : public QAbstractButton {
public:
    ColorChip(ColorWheelWidget& wheel, QWidget* parent);
    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void OpenWheel();

    ColorWheelWidget& wheel_;   // a do painel Cor: é ela que guarda a cor
    QPointer<QFrame> popup_;    // só existe enquanto está aberta
};

} // namespace Draw::Zones
