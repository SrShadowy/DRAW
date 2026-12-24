#pragma once

#include "../../core/canvas/canvas.hpp"
#include <QColor>
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QWidget>

namespace Draw {

// F44c — prévia de "Tamanho do Canvas": o desenho de agora com a folha nova por cima. O que sai da
// folha fica tingido; o que entra aparece como papel.
class CanvasResizePreview : public QWidget {
    Q_OBJECT

public:
    explicit CanvasResizePreview(QWidget* parent = nullptr);

    void SetDocument(const QImage& thumbnail, QSize size, const QColor& paper);
    void SetNewSize(QSize size, CanvasAnchor anchor);

    // Onde a folha de agora e a nova ficam no widget (a mesma escala para as duas).
    struct Sheets {
        QRectF now;
        QRectF resized;
    };
    [[nodiscard]] Sheets SheetRects() const;
    // Alguma parte da folha de agora fica de fora?
    [[nodiscard]] bool LosesContent() const noexcept;

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage thumbnail_;
    QColor paper_;
    QSize now_{1, 1};
    QSize new_{1, 1};
    CanvasAnchor anchor_ = CanvasAnchor::TopLeft;
};

} // namespace Draw
