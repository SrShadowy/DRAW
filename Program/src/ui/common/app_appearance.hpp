#pragma once

namespace Draw {

// Aparência independente do sistema, chamada uma vez depois de criar o QApplication:
//  - estilo-base Fusion: o que o QSS do tema não cobre (barra de rolagem, caixa de seleção, botões
//    de doca, molduras da barra de status) sai igual em todo sistema. Sem isso, Windows e Wine
//    desenham essas partes no estilo nativo claro por baixo do tema escuro;
//  - fonte de interface embutida (Program/resources): entra em `ui_font_family` depois das fontes
//    nativas, então só é usada onde elas não existem;
//  - ícone da janela e nome do `.desktop`: no Linux o sistema não tira o ícone do executável.
void InstallAppAppearance();

} // namespace Draw
