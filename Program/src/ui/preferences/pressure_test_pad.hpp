#pragma once

#include "../../brush/brush_sensors.hpp"
#include <QImage>
#include <QPointF>
#include <QWidget>
#include <vector>

namespace Draw {

// F49 — campo de teste da curva de pressão (Preferências → Pressão da caneta). Riscar com a caneta
// desenha um traço cuja espessura segue a pressão JÁ passada pela curva em edição e avisa a
// pressão crua e a ajustada. O mouse risca com pressão cheia sem passar pela curva, como no canvas. Não toca no documento.
class PressureTestPad : public QWidget {
    Q_OBJECT

public:
    explicit PressureTestPad(QWidget* parent = nullptr);

    void SetCurve(const std::vector<CurvePoint>& curve);
    void Clear();
    // O mesmo caminho do evento da mesa (os testes simulam a caneta por aqui).
    void PenAt(QPointF pos, double raw_pressure, bool pressed);
    void PenUp();
    [[nodiscard]] const QImage& Image() const noexcept { return image_; }

    [[nodiscard]] QSize sizeHint() const override;

signals:
    // Pressão crua e a que vira traço, de 0 a 1.
    void pressureSampled(double raw, double adjusted);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void tabletEvent(QTabletEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void StrokeTo(QPointF pos, double adjusted);   // o mouse vem direto, com pressão cheia

    std::vector<CurvePoint> curve_;
    QImage image_;
    QPointF last_pos_;
    double last_width_ = 0;
    bool drawing_ = false;
};

} // namespace Draw
