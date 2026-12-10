#pragma once

#include <QWidget>
#include <QImage>
#include <QPointF>
#include <vector>
#include "../../brush/brush_dab_variation.hpp"
#include "../../brush/brush_params.hpp"

namespace Draw {

// Área de teste rápido de traço na criação e configuração de pincéis
class BrushTestPadWidget : public QWidget {
    Q_OBJECT

public:
    explicit BrushTestPadWidget(QWidget* parent = nullptr);
    ~BrushTestPadWidget() override = default;

    void SetParams(const BrushParams& params);
    void Clear();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    BrushParams params_;
    DabRng rng_;
    std::vector<QPointF> sketch_points_;
    QImage canvas_;
    bool is_drawing_ = false;
    QPointF last_pos_{0, 0};
    double pending_distance_ = 0.0;

    void RenderDab(const QPointF& pos, const QPointF& dir_vec);
    void RenderSketch(const QPointF& pos);
    void RenderOneDab(const QPointF& pos, const QPointF& dir_vec, const DabVariation& variation);
};

} // namespace Draw
