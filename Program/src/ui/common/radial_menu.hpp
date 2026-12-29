#pragma once

#include <QPainterPath>
#include <QRect>
#include <QWidget>

namespace Draw {

// Menu em semicírculo em volta do cursor: uma fatia por QAction do widget (addAction), de cima para
// baixo (ou da esquerda para a direita, quando abre para cima ou para baixo). A escolha é pela
// direção: vale a fatia para onde se aponta, mesmo um pouco fora do arco. O nome aparece só na fatia
// apontada, para não cobrir o desenho. Ação sem ícone mostra o iconText(). Fecha no centro, longe do
// arco ou com Esc; setas e Enter também escolhem.
class RadialMenu : public QWidget {
    Q_OBJECT

public:
    explicit RadialMenu(QWidget* parent);

    // Abre com o centro em `global_center`, virado para onde há espaço no widget pai (o canvas), sem
    // cobrir os painéis: direita, esquerda, cima, baixo e, nos cantos, na diagonal. Só bem no canto o
    // centro se afasta do cursor, o mínimo para caber. O menu se apaga ao fechar. Chamar depois de
    // pôr todas as ações.
    void Popup(const QPoint& global_center);

    // Fatia sob o ponto (coordenadas do widget); kNoSlice no centro, atrás do lado reto ou longe do arco.
    [[nodiscard]] int SliceAt(const QPointF& pos) const;
    // Meio da fatia, em coordenadas do widget.
    [[nodiscard]] QPointF SliceCenter(int index) const;
    // Para onde o arco abre: 0 direita, 90 baixo, 180 esquerda, 270 cima.
    [[nodiscard]] int FacingDegrees() const noexcept { return facing_degrees_; }
    [[nodiscard]] QPointF Center() const noexcept { return center_; }

    static constexpr int kNoSlice = -1;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    [[nodiscard]] QRect WindowBounds(const QPoint& global_center) const;
    [[nodiscard]] QRect ParentBounds(const QRect& window_bounds) const;
    void ChooseFacing(const QPointF& global_center, const QRect& area, const QRect& window_bounds);
    [[nodiscard]] double SliceSpan() const;
    // Ângulo do ponto `position` do arco, contado em fatias (0 é o começo da primeira).
    [[nodiscard]] double AngleAt(double position) const;
    [[nodiscard]] QPointF PointAt(double radius, double angle) const;
    [[nodiscard]] QPainterPath SlicePath(int index) const;
    [[nodiscard]] QRectF LabelRect(int index) const;
    void Highlight(int index);
    void Choose(int index);

    QPointF center_;
    int facing_degrees_ = 0;
    int highlighted_ = kNoSlice;
    bool pressed_ = false;
};

} // namespace Draw
