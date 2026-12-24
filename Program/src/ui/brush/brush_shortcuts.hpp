#pragma once

#include "../../brush/brush_preset.hpp"

#include <QKeySequence>
#include <string>
#include <vector>

namespace Draw {

class ShortcutRegistry;

// F34f — o atalho de teclado de um pincel, comparado com os do programa (registry vigente) e com os
// dos outros pincéis. Um só lugar, para o editor, as Preferências, a barra e a importação
// concordarem sobre o que é conflito.
[[nodiscard]] QKeySequence BrushShortcutOf(const BrushPreset& preset);

// Primeiro pincel da biblioteca com esta combinação (nullptr = livre). `ignored_id` pula o próprio.
[[nodiscard]] const BrushPreset* FindBrushByShortcut(const QKeySequence& sequence,
                                                     const std::string& ignored_id = {});

// Pincéis que chegam de um arquivo: tira o atalho dos que usam uma tecla já ocupada pelo programa,
// pela biblioteca ou por outro da mesma leva. Devolve quantos perderam o atalho.
int DropTakenBrushShortcuts(std::vector<BrushPreset>& incoming, const ShortcutRegistry& registry);

} // namespace Draw
