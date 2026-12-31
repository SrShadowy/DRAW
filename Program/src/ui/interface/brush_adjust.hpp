#pragma once

// Os dois ajustes que mais mudam o traço, com a amostra grande em cima: fica na janelinha do pincel.
// São os mesmos deslizantes do painel Básico, repetidos.

#include <QTimer>
#include <QWidget>

class QLabel;

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

class BrushAdjust : public QWidget {
    Q_OBJECT

public:
    BrushAdjust(ToolPanelWidget& panel, QWidget* parent);

private:
    void DrawSample();

    ToolPanelWidget& panel_;
    QLabel* sample_ = nullptr;
    QTimer refresh_;   // arrastar um deslizante não refaz o traço a cada passo
};

} // namespace Draw::Zones
