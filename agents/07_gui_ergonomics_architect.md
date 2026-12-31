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
- Uma tecla tem um dono só: o editor do pincel recusa a que o programa ou outro pincel usa, e
  Preferências → Atalhos recusa a que um pincel usa. Se o conflito já existe (padrões restaurados),
  a tecla fica com o programa e a dica do pincel na barra avisa. Cópia e pincel importado com tecla
  ocupada ficam sem atalho.
- `Ctrl+Alt` + arrastar com ferramenta de pincel: a vertical muda o tamanho e a horizontal a
  densidade, sem pintar; o anel fica no ponto inicial e mostra os dois valores; soltar confirma.
  O sentido de cada eixo se escolhe em Preferências → Caneta e teclas. Tem prioridade sobre o
  conta-gotas do `Alt`; `Alt` sozinho continua pegando cor.
- Cada slider do painel de ferramentas tem ao lado uma caixa com o valor, que também aceita
  digitar: Enter ou clicar fora aplica; Esc, vazio ou texto inválido volta ao valor de antes. O
  tamanho do pincel é em px, com vírgula ou ponto (0,5 a 5000). Depois de aplicar, o foco sai da
  caixa e os atalhos do teclado voltam a valer.
- **Abrir recente** (menu Arquivo): os 10 últimos arquivos abertos, salvos com outro nome ou
  importados, o mais recente em cima, e "Limpar lista". Arquivo que sumiu sai da lista com aviso.
- **Tela inicial** (Preferências → Tela inicial): o que abrir na próxima abertura: nada (janela sem
  documento), opções de novo canvas (o diálogo de tamanho), o canvas padrão (como sempre) ou o último
  trabalho (o desenho mais recente de "Abrir recente"; imagem, só se não houver desenho). Cancelar o
  diálogo ou não achar o arquivo abre o canvas padrão. Aberto com um arquivo, vale só o arquivo.
- Entrada interrompida não prende o trabalho: se o soltar do mouse se perder (mouse sem fio
  dormindo/reconectando, foco trocado no meio do arrasto), o traço/navegação termina no próximo
  mover sem botão ou na próxima pressão, e a entrada seguinte volta a valer.

Cores e medidas vêm do tema ([`docs/THEME_SYSTEM.md`](../docs/THEME_SYSTEM.md)). A descrição da
interface está em [`docs/INTERFACE.md`](../docs/INTERFACE.md).
- **Painéis do pincel** (F62): o painel Ferramentas é dividido em Ferramentas (lista de pincéis),
  Estabilizador, Básico e Mais, cada um um painel que se arrasta pela barra de título para empilhar,
  pôr lado a lado, em abas (soltar um em cima do outro) ou solto; a linha entre painéis muda a
  altura. Os ícones das ferramentas ficam numa barra vertical na borda da janela. Básico mostra o
  pincel ou as opções da ferramenta ativa (balde, seleção, mover, régua, Linework); sem opções, o
  painel avisa em vez de sumir. Visualização → Painéis reabre o que foi fechado e "Arrumar painéis
  como de fábrica" desfaz tudo. O arranjo vai junto do layout e dos perfis.
- **Histórico** (2026-12-17): painel com os passos do documento aberto, do mais antigo ao mais novo;
  o atual fica marcado e os desfeitos vão no fim, apagados e em itálico. Clicar num passo leva o
  documento até ele de uma vez; "Início" desfaz tudo. Cada linha diz a ferramenta ou ação e a camada
  ("Caneta — Camada 1"). Passos iguais seguidos viram uma linha só ("× 12"), que abre para escolher
  um no meio. Embaixo, Desfazer, Refazer e quantos passos e MB estão em uso; se passos antigos já
  saíram pelo limite, a primeira linha avisa. Numa sala do Draw Coop mostra só os passos de quem usa
  o programa, que são os que ele pode desfazer. Nasce fechado (a barra de abas passaria do limite de
  altura em tela de 768): Visualização → Painéis → Histórico abre em aba com Camadas, na frente.
- **Teclas e caneta** (Preferências → Caneta e teclas): cada função de modificador (reta, conta-gotas
  temporário, mão, zoom/girar ao arrastar, proporção/distorcer no transformar, somar/subtrair
  seleção) escolhe Shift, Ctrl, Alt, Espaço (só a mão) ou Nenhuma; conflito é recusado com aviso.
  Os dois botões laterais da caneta (clique direito e do meio no driver) escolhem Nenhum, Mão,
  Conta-gotas, Borracha enquanto segura, Zoom/Girar ao arrastar, Menu do canvas ou um atalho; botão lateral nunca
  pinta. De fábrica: botão de baixo = Menu do canvas (o do clique direito), de cima = Mão. Na mesma aba, a caixa "Em traço
  pesado, não prender o cursor nem a janela" (de fábrica marcada) liga a fila do traço pesado
  (ver `08_viewport_render_optimizer.md`); "Restaurar teclas e botões padrão" a marca de novo.
  Logo abaixo, "Experimental: pincel de pigmento em segundo plano" (de fábrica desmarcada): com
  ela, o Óleo Real e os outros pincéis de pigmento mostram na hora uma faixa cinza do gesto e a
  tinta vai entrando aos poucos; dar zoom, mover a vista, trocar de aba, clicar nos painéis e
  riscar outro traço não esperam o cálculo, nem trocar de ferramenta, pincel, cor ou vista (tecla ou
  menu), abrir um menu ou escolher outra camada. Editar, salvar ou fechar esse documento espera, com
  o aviso "Aplicando pincelada…", e o salvamento automático só acontece depois que ele termina.
- **Forma automática** (segurar a caneta parada no fim do traço): a forma reconhecida aparece como
  prévia; mover a caneta estica a partir do centro (na reta, a ponta segue a caneta), Shift mantém a
  proporção, soltar aplica e Esc fica com o traço à mão. Ctrl+Z devolve o traço à mão. Com pincel
  gigante a forma vai aparecendo aos poucos, com o aviso "desenhando...": dá para dar zoom e mover a
  vista enquanto isso, e qualquer outra ação espera a forma terminar.
- **Pressão da caneta** (Preferências → Caneta e teclas): uma curva só, para todos os pincéis e
  qualquer mesa, entre a força feita na caneta e a pressão que o pincel recebe. Até 8 pontos,
  editados como a curva dos sensores do pincel; atalhos Linear (de fábrica), Suave e Firme; um
  campo para riscar e ver as duas pressões em porcentagem. Vale para o pincel e o Linework; o
  mouse pinta sempre com pressão cheia. Os sensores de cada pincel agem por cima da curva. O ponto
  já sai ajustado, então a gravação do traço e o outro lado do coop recebem o mesmo valor.
