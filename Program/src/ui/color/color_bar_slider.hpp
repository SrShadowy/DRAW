#pragma once

#include <QBrush>
#include <QRectF>
#include <QSlider>

namespace Draw {

// Slider de um componente de cor: a barra mostra a cor que cada posição daria, e o marcador fica
// embaixo dela para não esconder a cor. Clicar em qualquer ponto leva o marcador até lá. Teclado,
// roda do mouse, faixa e sinais são os do QSlider.
class ColorBarSlider : public QSlider {
    Q_OBJECT

public:
    explicit ColorBarSlider(QWidget* parent = nullptr);

    // Cores da barra, da esquerda (mínimo) para a direita (máximo). Iguais às de agora não repintam.
    void SetStops(const QGradientStops& stops);
    [[nodiscard]] const QGradientStops& Stops() const noexcept { return stops_; }

    [[nodiscard]] QRectF BarRect() const noexcept;
    [[nodiscard]] double XForValue(int value) const noexcept;
    [[nodiscard]] int ValueAt(double x) const noexcept;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QGradientStops stops_;
};

} // namespace Draw
