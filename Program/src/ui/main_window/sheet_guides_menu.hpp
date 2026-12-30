#pragma once

class StartMain;

namespace Ui {
class StartMain;
}

namespace Draw {

// F41h/F41i — Visualização → Réguas e Guias: liga as ações, as réguas do canvas e as opções guardadas.
class SheetGuidesMenu {
public:
    static void Install(::StartMain& window, Ui::StartMain& ui);
};

} // namespace Draw
