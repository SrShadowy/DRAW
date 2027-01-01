#pragma once

class QPoint;
class StartMain;

namespace Ui {
class StartMain;
}

namespace Draw {

class CanvasWidget;

// F41h/F41i — Visualização → Réguas e Guias: liga as ações, as réguas do canvas e as opções guardadas.
class SheetGuidesMenu {
public:
    static void Install(::StartMain& window, Ui::StartMain& ui);
    // Clique direito em cima de uma guia. false = não havia guia ali (vale o menu do canvas).
    static bool ShowForGuideAt(CanvasWidget& canvas, const QPoint& global_pos);
    // F41g: o mesmo em cima de uma régua do traço ou de uma linha de espelho solta, com a ferramenta Régua.
    static bool ShowForRulerAt(CanvasWidget& canvas, const QPoint& global_pos);
};

} // namespace Draw
