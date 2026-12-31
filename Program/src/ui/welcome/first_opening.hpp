#pragma once

#include <QString>

class StartMain;

namespace Draw::Welcome {

// Nada gravado ainda: nem preferências, nem arranjo das janelas.
[[nodiscard]] bool IsFirstOpening(const QString& data_folder);

// Antes de a janela existir: ela já nasce no idioma, no tema e na interface escolhidos. Só na primeira
// abertura; pular fica com o que está na tela e não pergunta de novo.
void RunOnFirstOpening();

// Ajuda → Boas-vindas, com o programa aberto. Fechar no meio não muda nada.
void ShowAgain(StartMain& window);

} // namespace Draw::Welcome
