#pragma once

#include "../../io/user_settings_language_io.hpp"

namespace Draw {

// O texto em português no código é a chave; a tradução vem de resources/i18n (ver o README de lá).
// Texto sem tradução aparece em português.

// O idioma em vigor: o guardado ou, sem escolha, o do sistema (português só se ele estiver em português).
[[nodiscard]] UiLanguage ResolveUiLanguage(UiLanguage saved);

// Troca o idioma dos textos criados daqui em diante. false = a tradução não carregou.
bool InstallUiLanguage(UiLanguage language);

// Lê o idioma guardado e aplica. Chamar depois do QApplication e antes de criar a janela.
void InstallSavedUiLanguage();

} // namespace Draw
