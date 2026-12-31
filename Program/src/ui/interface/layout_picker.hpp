#pragma once

// A lista "Layout" da barra rápida nas interfaces por zonas. Lá, um layout guardado é uma interface: a
// lista mostra as de fábrica e as do usuário, em vez dos perfis dos painéis encaixados.
//
// Cada função devolve falso, sem fazer nada, quando a janela está com os painéis encaixados.

class StartMain;

namespace Draw::Zones {

bool RefreshLayoutPicker(StartMain& window);
bool PickLayout(StartMain& window, int index);
// Pergunta o nome e guarda o arranjo de agora com ele.
bool AskAndSaveLayout(StartMain& window);

} // namespace Draw::Zones
