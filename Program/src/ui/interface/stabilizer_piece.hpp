#pragma once

class QWidget;

namespace Draw {
class ToolPanelWidget;
}

namespace Draw::Zones {

// O nível do estabilizador numa lista da barra, com o que cada nível faz escrito ao lado dele.
[[nodiscard]] QWidget* MakeStabilizerPiece(ToolPanelWidget& panel, QWidget* parent);

} // namespace Draw::Zones
