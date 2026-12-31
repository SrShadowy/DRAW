#pragma once

// As ajudas do traço na barra: pressão da caneta, simetria e guia. Cada botão liga e desliga; a
// setinha da simetria e da guia escolhe o tipo, na mesma lista do painel da Régua.

#include <QString>

class QToolButton;
class QWidget;

namespace Draw {
class CanvasWidget;
class ToolPanelWidget;
}

namespace Draw::Zones {

[[nodiscard]] QToolButton* MakePressureSwitch(CanvasWidget& canvas, QWidget* parent);
[[nodiscard]] QToolButton* MakeSymmetrySwitch(CanvasWidget& canvas, ToolPanelWidget& panel, QWidget* parent);
// Régua ligada sem régua no desenho não faz nada: aí o botão já entrega a ferramenta que a desenha.
[[nodiscard]] QToolButton* MakeGuideSwitch(CanvasWidget& canvas, ToolPanelWidget& panel, QWidget* parent);

} // namespace Draw::Zones
