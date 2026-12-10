#ifndef REFERENCE_WINDOW_H
#define REFERENCE_WINDOW_H

#include <QImage>
#include <QPointF>
#include <QWidget>

#include "../../core/types.hpp"

namespace Ui {
class reference_window;
}

// F29 — janela de referencia desenhada em reference_window.ui. A imagem nao e documento:
// nao cria camada, nao entra no historico e nao e exportada. Zoom/giro sao so apresentacao (I7).
class reference_window : public QWidget
{
    Q_OBJECT

public:
    static constexpr double kMinZoom = 0.05;
    static constexpr double kMaxZoom = 16.0;
    static constexpr double kZoomStep = 1.25;
    static constexpr double kRotationStepDeg = 15.0;

    explicit reference_window(QWidget *parent = nullptr);
    ~reference_window() override;

    void SetImage(const QImage &image);
    [[nodiscard]] bool HasImage() const noexcept { return !image_.isNull(); }
    [[nodiscard]] double Zoom() const noexcept { return zoom_; }
    [[nodiscard]] double RotationDegrees() const noexcept { return rotation_deg_; }
    void SetZoom(double zoom);
    void SetRotationDegrees(double degrees);
    void SetPickMode(bool on) noexcept;
    [[nodiscard]] bool IsPickMode() const noexcept { return pick_mode_; }
    // Retangulo da area de imagem dentro da janela (coordenadas da propria janela).
    [[nodiscard]] QRect ImageArea() const noexcept;

    // Mesmo caminho do clique do mouse; a posicao e relativa a ImageArea().
    void PickColorAt(const QPointF &view_pos);

signals:
    void colorPicked(Draw::Color32 color);
    void windowClosed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void ConnectButtons();
    void PaintImage(QPainter &painter, const QRect &area);
    [[nodiscard]] QPointF ImagePointAt(const QPointF &view_pos) const noexcept;

    Ui::reference_window *ui;
    QImage image_;
    double zoom_ = 1.0;
    double rotation_deg_ = 0.0;
    bool pick_mode_ = false;
};

#endif // REFERENCE_WINDOW_H
