#pragma once

#include <QPixmap>
#include <QVariantAnimation>
#include <QWidget>

namespace Draw {

// Uma figura que balança de leve, sem pressa. Parada quando não está à vista ou quando o sistema pede
// menos movimento.
class FloatingPicture : public QWidget {
    Q_OBJECT

public:
    explicit FloatingPicture(QWidget* parent = nullptr);

    // Outra altura: a figura cresce ou encolhe até lá.
    void Show(const QString& path, int height_px);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void SetHeight(int height_px);

    QString path_;
    QPixmap original_;
    QPixmap scaled_;
    int height_px_ = 0;
    QVariantAnimation sway_;     // 0 a 1, em volta
    QVariantAnimation resize_;
};

} // namespace Draw
