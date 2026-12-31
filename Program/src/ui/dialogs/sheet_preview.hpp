#pragma once

#include "../../tools/sheet_guides.hpp"
#include <QColor>
#include <QRectF>
#include <QSize>
#include <QWidget>

namespace Draw {

// A folha que "Novo Canvas" vai criar: a proporção, a cor do papel (quadriculado = transparente) e as
// margens escolhidas.
class SheetPreview : public QWidget {
    Q_OBJECT

public:
    explicit SheetPreview(QWidget* parent = nullptr);

    struct Sheet {
        QSize size{1, 1};
        double dpi = 1;
        QColor paper = Qt::white;
        SheetMargins margins;
    };
    void SetSheet(const Sheet& sheet);
    [[nodiscard]] QRectF SheetRect() const;

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void PaintMargins(QPainter& painter, const QRectF& place) const;

    Sheet sheet_;
};

} // namespace Draw
