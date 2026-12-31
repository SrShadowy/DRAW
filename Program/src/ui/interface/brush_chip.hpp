#pragma once

// O pincel em uso, com o traço e o nome dele. O clique abre a janelinha de trocar.

#include "brush_picker.hpp"
#include <QColor>
#include <QPointer>
#include <QTimer>
#include <QToolButton>

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

class BrushChip : public QToolButton {
    Q_OBJECT

public:
    BrushChip(ToolPanelWidget& panel, QWidget* parent);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] BrushPicker* Picker() const noexcept { return picker_; }

    // Embaixo de `anchor`: outra peça da barra também pode pedir a janelinha.
    void OpenPicker(const QWidget& anchor);

signals:
    void advancedRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void FollowTool();
    void Refresh();

    ToolPanelWidget& panel_;
    QPointer<BrushPicker> picker_;
    QTimer refresh_;      // arrastar um deslizante não refaz o traço a cada passo
    QPixmap sample_;      // vazio: a ferramenta não deixa traço, vale o ícone
    bool paints_ = true;
    QIcon icon_;
    QIcon arrow_;
    QColor ink_;          // a cor com que o traço foi desenhado
    QString name_;
};

} // namespace Draw::Zones
