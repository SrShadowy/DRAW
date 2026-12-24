#pragma once

#include "../../core/effects/gradient_ramp.hpp"
#include <QRectF>
#include <QWidget>

class QPainter;

namespace Draw {

// Desenha a rampa da esquerda para a direita sobre o xadrez, que aparece onde ela é translúcida.
void PaintGradientRamp(QPainter& painter, const QRect& rect, const GradientRamp& ramp);

// F55 — a barra do degradê com um marcador por parada. Clicar num marcador o escolhe, arrastar muda a
// posição, clicar na barra põe uma parada nova com a cor daquele ponto e dois cliques pedem a cor.
class GradientBar : public QWidget {
    Q_OBJECT

public:
    explicit GradientBar(QWidget* parent = nullptr);

    void SetGradient(const GradientPreset& gradient, int selected);
    void SetColors(Color32 primary, Color32 secondary);
    [[nodiscard]] const GradientPreset& Gradient() const noexcept { return gradient_; }
    [[nodiscard]] int Selected() const noexcept { return selected_; }
    // Muda a posição da parada escolhida, que troca de lugar na lista ao passar por outra.
    void MoveSelected(int position);

    [[nodiscard]] double XForPosition(int position) const noexcept;
    [[nodiscard]] int PositionAt(double x) const noexcept;
    [[nodiscard]] QSize sizeHint() const override;

signals:
    void selectionChanged();
    void stopsChanged();
    void colorRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] QRect BarRect() const noexcept;
    [[nodiscard]] int StopAt(double x) const noexcept;   // -1 = nenhum marcador perto
    void AddStop(int position);

    GradientPreset gradient_;
    Color32 primary_ = Color32::Black();
    Color32 secondary_ = Color32::White();
    int selected_ = 0;
    bool dragging_ = false;
};

} // namespace Draw
