#pragma once

#include "../dialogs/reference_item.hpp"
#include <QPointer>
#include <QTimer>
#include <QWidget>

class QLabel;

namespace Draw {

class CanvasWidget;
class ReferenceDetailView;

// O ponto onde a caneta está, visto de perto: a referência e, se ela estiver ligada, o mesmo pedaço do
// desenho ao lado, os dois na mesma escala. Um painel que o ReferenceDock prende num canto.
class ReferenceDetail : public QWidget {
    Q_OBJECT

public:
    ReferenceDetail(QWidget* parent, CanvasWidget& canvas);

    void Point(const ReferenceItem& item, const QPointF& uv);
    [[nodiscard]] QWidget& Header() const noexcept { return *header_; }
    [[nodiscard]] ReferenceDetailView& View() const noexcept { return *view_; }

signals:
    void closed();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void SetName(const QString& name);

    QWidget* header_ = nullptr;
    QLabel* title_ = nullptr;
    ReferenceDetailView* view_ = nullptr;
};

class ReferenceDetailView : public QWidget {
    Q_OBJECT

public:
    static constexpr double kMinZoom = 1;
    static constexpr double kMaxZoom = 20;

    ReferenceDetailView(QWidget* parent, CanvasWidget& canvas);

    void Point(const ReferenceItem& item, const QPointF& uv);
    void SetZoom(double zoom);
    [[nodiscard]] double Zoom() const noexcept { return zoom_; }

signals:
    void zoomChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void PaintReferenceSide(QPainter& painter, const QRect& area) const;
    void PaintDrawingSide(QPainter& painter, const QRect& area) const;

    QPointer<CanvasWidget> canvas_;
    ReferenceItem item_;
    QPointF uv_;
    bool has_item_ = false;
    bool tones_ = false;
    double zoom_ = 3;
    QTimer refresh_;   // o desenho mudou ou a caneta andou: uma pintura por vez
};

} // namespace Draw
