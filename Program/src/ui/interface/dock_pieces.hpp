#pragma once

// Que painel da janela encaixada vira que peça das zonas: na ida (PieceBank) e na volta.

namespace Draw::Zones {

struct DockPiece {
    const char* dock;
    const char* piece;
};
// A Sala fica de fora: ela abre e fecha sozinha com a conexão e continua sendo um painel encaixado.
inline constexpr DockPiece kDockPieces[] = {
    {"DockTool", "pinceis"},   {"DockBrushStabilizer", "estab"}, {"DockBrushBasic", "basico"},
    {"DockBrushMore", "mais"}, {"DockScratchpad", "rasc"},       {"DockColor", "cor"},
    {"DockLayer", "camadas"},  {"DockHistory", "hist"},          {"DockRecentColors", "recentes"},
};

} // namespace Draw::Zones
