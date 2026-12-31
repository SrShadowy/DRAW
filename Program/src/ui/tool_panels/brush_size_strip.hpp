#pragma once

// Tamanhos prontos do pincel, cada um com a ponta dele em escala, para ver quem é maior. O em uso fica
// aceso.

#include "../../brush/brush_params.hpp"
#include <QPixmap>
#include <QTimer>
#include <QWidget>

namespace Draw {

class BrushSizeStrip : public QWidget {
    Q_OBJECT

public:
    explicit BrushSizeStrip(QWidget* parent = nullptr);

    // Os ajustes do pincel em uso: o tamanho que acende e a ponta que os botões mostram.
    void SetParams(const BrushParams& params);
    [[nodiscard]] QPixmap TipAt(int index) const { return tips_.value(index); }   // vazia: uma bolinha
    [[nodiscard]] int Count() const;
    [[nodiscard]] double SizeAt(int index) const;
    [[nodiscard]] int CurrentIndex() const;   // -1: o tamanho de agora não é um dos prontos
    [[nodiscard]] QRect ButtonRect(int index) const;   // index == Count(): o "…" com todos os tamanhos

signals:
    void sizePicked(double size_px);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    [[nodiscard]] int IndexAt(const QPoint& pos) const;
    void SetHovered(int index);
    void OfferAllSizes();

    void DrawTips();

    BrushParams params_;
    QList<QPixmap> tips_;
    QTimer tip_wait_;   // junta os avisos de quem arrasta um deslizante
    double current_px_ = 0;
    int hovered_ = -1;
};

} // namespace Draw
