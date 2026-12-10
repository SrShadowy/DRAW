#pragma once

#include "../../brush/brush_sensors.hpp"
#include <QWidget>
#include <vector>

namespace Draw {

// Editor de pincel, bloco 5 — curva de um sensor (entrada → efeito, ambos de 0 a 1). Arrastar move um
// ponto (entre os vizinhos; as pontas só sobem e descem), clicar no vazio cria um, botão direito num
// ponto do meio apaga. Até kMaxCurvePoints pontos.
class BrushCurveEditor : public QWidget {
    Q_OBJECT

public:
    explicit BrushCurveEditor(QWidget* parent = nullptr);

    void SetCurve(const std::vector<CurvePoint>& curve);   // não emite
    [[nodiscard]] const std::vector<CurvePoint>& Curve() const noexcept { return curve_; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

    // Posição de tela de um ponto da curva e o inverso (testes simulam cliques por elas).
    [[nodiscard]] QPointF ToScreen(CurvePoint p) const;
    [[nodiscard]] CurvePoint FromScreen(QPointF pos) const;

signals:
    void curveChanged(const std::vector<CurvePoint>& curve);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    [[nodiscard]] QRectF PlotRect() const;
    [[nodiscard]] int PointAt(QPointF pos) const;   // -1 = nenhum
    void MovePoint(int index, QPointF pos);

    std::vector<CurvePoint> curve_{{0, 0}, {1, 1}};
    int dragging_ = -1;
};

} // namespace Draw
