# 07 — Interface e ergonomia

A interface deve sumir durante o trabalho: quem desenha pensa no desenho, não no programa.

- Tarefas frequentes (pincel, cor, camadas) ficam nos painéis, sem janela modal.
- Mostre só as opções da ferramenta ativa.
- Os controles não mudam de lugar sozinhos (a memória muscular importa).
- Mudou um controle, o valor na tela e o motor mudam na hora.
- Sem animações ou enfeites que disputem atenção com a ilustração.
- Widgets não devem roubar os atalhos globais (`X`, `H`, `Ctrl +/-`, `Espaço`).
- Todo atalho de teclado novo entra no registro editável (Preferências → Atalhos), nunca fixo no
  código. Pincel no estilo Photoshop: `[`/`]` tamanho, `Shift+[`/`Shift+]` dureza, `1`…`0`
  densidade de 10% a 100%; aumentar/diminuir densidade existem sem tecla de fábrica.
- `Ctrl+Alt` + arrastar com ferramenta de pincel: a vertical muda o tamanho e a horizontal a
  densidade, sem pintar; o anel fica no ponto inicial e mostra os dois valores; soltar confirma.
  O sentido de cada eixo se escolhe em Preferências → Teclas e caneta. Tem prioridade sobre o
  conta-gotas do `Alt`; `Alt` sozinho continua pegando cor.
- Cada slider do painel de ferramentas tem ao lado uma caixa com o valor, que também aceita
  digitar: Enter ou clicar fora aplica; Esc, vazio ou texto inválido volta ao valor de antes. O
  tamanho do pincel é em px, com vírgula ou ponto (0,5 a 5000). Depois de aplicar, o foco sai da
  caixa e os atalhos do teclado voltam a valer.
- **Abrir recente** (menu Arquivo): os 10 últimos arquivos abertos, salvos com outro nome ou
  importados, o mais recente em cima, e "Limpar lista". Arquivo que sumiu sai da lista com aviso.
- Entrada interrompida não prende o trabalho: se o soltar do mouse se perder (mouse sem fio
  dormindo/reconectando, foco trocado no meio do arrasto), o traço/navegação termina no próximo
  mover sem botão ou na próxima pressão, e a entrada seguinte volta a valer.

Cores e medidas vêm do tema ([`docs/THEME_SYSTEM.md`](../docs/THEME_SYSTEM.md)). A descrição da
interface está em [`docs/INTERFACE.md`](../docs/INTERFACE.md).
- **Painéis do pincel** (F60): o painel Ferramentas é dividido em Ferramentas (lista de pincéis),
  Estabilizador, Básico e Mais, cada um um painel que se arrasta pela barra de título para empilhar,
  pôr lado a lado, em abas (soltar um em cima do outro) ou solto; a linha entre painéis muda a
  altura. Os ícones das ferramentas ficam numa barra vertical na borda da janela. Básico mostra o
  pincel ou as opções da ferramenta ativa (balde, seleção, mover, régua, Linework); sem opções, o
  painel avisa em vez de sumir. Visualização → Painéis reabre o que foi fechado e "Arrumar painéis
  como de fábrica" desfaz tudo. O arranjo vai junto do layout e dos perfis.
- **Teclas e caneta** (Preferências → Teclas e caneta): cada função de modificador (reta, conta-gotas
  temporário, mão, zoom/girar ao arrastar, proporção/distorcer no transformar, somar/subtrair
  seleção) escolhe Shift, Ctrl, Alt, Espaço (só a mão) ou Nenhuma; conflito é recusado com aviso.
  Os dois botões laterais da caneta (clique direito e do meio no driver) escolhem Nenhum, Mão,
  Conta-gotas, Borracha enquanto segura, Zoom/Girar ao arrastar ou um atalho; botão lateral nunca
  pinta. De fábrica: botão de baixo = Nenhum, de cima = Mão.
- **Pressão da caneta** (Preferências → Pressão da caneta): uma curva só, para todos os pincéis e
  qualquer mesa, entre a força feita na caneta e a pressão que o pincel recebe. Até 8 pontos,
  editados como a curva dos sensores do pincel; atalhos Linear (de fábrica), Suave e Firme; um
  campo para riscar e ver as duas pressões em porcentagem. Vale para o pincel e o Linework; o
  mouse pinta sempre com pressão cheia. Os sensores de cada pincel agem por cima da curva. O ponto
  já sai ajustado, então a gravação do traço e o outro lado do coop recebem o mesmo valor.
