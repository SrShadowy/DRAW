# 12 — Seleção e transformação

- **Seleção**: retângulo, laço e varinha mágica; também selecionar tudo e inverter.
- A varinha detecta por padrão em **todas as camadas visíveis**; o painel da varinha permite
  escolher **camada atual** ou **camadas de referência**. A seleção vale para o documento inteiro;
  a pintura continua indo só para a camada ativa.
- **Caneta de seleção** e **Borracha de seleção** (junto das outras ferramentas de seleção): o
  traço entra na seleção ou sai dela, com borda dura e a espessura do slider Tamanho (o mesmo anel
  do cursor dos pincéis; `[` e `]` valem). Não pintam a camada. Enquanto arrasta aparece a faixa
  do traço; ao soltar, o contorno. Cada traço é um passo do histórico. A caneta com `Ctrl` tira;
  a borracha sem nada selecionado não faz nada. O estabilizador e a pressão não entram.
- `Shift` soma à seleção e `Ctrl` subtrai.
- **Expandir/Encolher** (Propriedades [Seleção]): cresce/encolhe a borda em 1–64 px, com
  **Arredondar Canto.** Retângulo com canto reto muda só a caixa; com canto redondo vira máscara
  redonda. Laço/varinha usam elemento quadrado (reto) ou disco (redondo). Encolher trata a borda do
  canvas como fora da seleção. O passo entra no histórico.
- Selecionar, inverter, desmarcar e expandir/encolher são passos do histórico (`Ctrl+Z`/`Ctrl+Y`).
  Mover, transformar, recortar e redimensionar devolvem a seleção junto com os pixels no mesmo passo.
- A pintura respeita a seleção: fora dela nada muda.
- **Girar e espelhar o documento** (menu Imagem): girar 90° horário, 90° anti-horário, 180°,
  espelhar na horizontal e na vertical. Muda a FOLHA, não a vista (os de Visualização giram só a
  vista): todas as camadas, máscaras, tinta molhada, Linework e a seleção juntos; no giro de 90°
  largura e altura trocam. Cada pixel vai para um lugar exato (quatro giros devolvem o mesmo
  desenho). Um passo de desfazer com o nome da operação. Numa sala do Draw Coop vale só na tela de
  quem aplicou: gira/espelha a vista, não a folha, e não vai para os outros. Guias de perspectiva,
  régua e simetria não giram junto.
- **Laço do Balde** (F23e): pinta, num gesto só, o miolo das formas fechadas que cabem inteiras no
  laço, começando pelo fundo; uma forma que vaza para fora do laço fica de fora. A caixa **Fechar
  formas abertas** (só no modo Laço) faz uma forma com abertura menor que "Fechar vãos" contar como
  fechada: ela é pintada até a linha e o fundo de fora continua intocado. Ligar a caixa com
  "Fechar vãos" em 0 sugere 8 px.
- **Forma à mão** (modo do Balde, F63): desenha-se o contorno e, ao soltar, ele sai preenchido com a
  cor ativa — borda **suave** (cobertura exata do contorno em cada pixel). Não detecta nada: as
  opções de detecção do balde somem nesse modo. A cor transparente apaga (a borda apaga em
  proporção). Respeita seleção, camada bloqueada e transparência bloqueada. Um passo de desfazer,
  "Preencher Forma"; no coop vai pelo mesmo caminho do balde. Borda dura = laço de seleção +
  Preencher Seleção (mesmos pixels).
- **Transformação livre** (`Ctrl+T`): mover, escalar, girar, inclinar, distorcer e espelhar, com
  confirmação ou cancelamento. Os pixels originais ficam guardados até o fim, para o borrão de
  reamostragem não se acumular. O quadro, as alças e a folga do clique têm tamanho fixo **na tela**
  em qualquer zoom (num canvas grande visto de longe continuam visíveis e fáceis de pegar); o
  mesmo vale para a moldura do recorte, a linha do gradiente e a reta-guia do `Shift`.
- **Grupo e várias camadas**: com um grupo ativo, **Mover** e **Ctrl+T** agem em tudo o que está
  dentro dele (subgrupos incluídos); com várias camadas marcadas no painel, agem em todas elas. As
  camadas continuam separadas (não achata) e recebem a mesma transformação; o gesto inteiro é um
  passo de desfazer. Sem seleção de pixels, o quadro do Ctrl+T cobre a união do conteúdo.
  Camada oculta dentro do alvo viaja junto; bloqueada (ou dentro de grupo bloqueado) e Linework
  ficam de fora. Numa sala do Draw Coop vale igual, se todas as camadas do gesto são
  suas (a máscara vai junto); um Ctrl+Z na sala desfaz o gesto inteiro.
- **Liquify** (ferramenta própria na faixa, F22): deforma a camada ativa com um pincel; com uma
  pasta ativa ou várias camadas marcadas no painel, deforma todas juntas, com a mesma deformação
  (linha, cor e sombra continuam alinhadas) e um passo de desfazer só. Vale a mesma regra de Mover
  e Ctrl+T em grupo: bloqueada e Linework ficam de fora, oculta dentro do alvo vai junto. Em
  **Camadas**, na seção da ferramenta, dá para trocar "Selecionada / grupo" por "Todas as
  visíveis": aí tudo o que aparece no canvas deforma junto, seja qual for a camada ativa (oculta,
  bloqueada e Linework de fora). Modos:
  empurrar, girar (horário e anti-horário), encolher, inflar, restaurar e suavizar; tamanho pelo
  slider Tamanho (8 a 2000 px, com o anel do cursor), força, dureza e pressão da caneta na seção
  Propriedades [Liquify]. O primeiro gesto abre uma **sessão**: a deformação aparece na hora e o
  desenho é sempre recalculado do original (passar várias vezes não borra; cor interpolada com o
  alfa, sem halo). `Enter`, trocar de ferramenta ou de documento **aplica** (um passo de desfazer
  para a sessão inteira; um gesto em outra camada aplica a anterior e abre outra); `Esc` cancela; `Ctrl+Z` volta o último gesto; "Restaurar tudo"
  zera sem sair. Com o ponteiro parado, todos os modos menos Empurrar seguem agindo. Respeita a
  seleção, a camada bloqueada (não age) e a transparência bloqueada (o alfa fica, a cor se move). A
  máscara e a tinta molhada da camada deformam junto. Qualquer outra edição com a sessão aberta a
  aplica antes. **Numa sala do Draw Coop** não há sessão: cada gesto é aplicado ao soltar e os
  outros o veem nessa hora (sem prévia ao vivo); um `Ctrl+Z` na sala desfaz o gesto inteiro, em
  todas as camadas. Vale se todas as camadas do gesto são suas; a máscara deforma junto, a tinta
  molhada não deforma lá. Em troca, gestos seguidos na sala reamostram o resultado do anterior.
- `Shift` ao escalar mantém a proporção: no canto a escala acompanha a diagonal; na alça lateral
  a outra dimensão vem junto, centrada. No giro, `Shift` prende em passos de 15°.
- **Ajuste fino pelas setas** (como Photoshop/Clip Studio): 1 px, `Shift` = 10 px. Com a
  transformação aberta move o quadro; com **Mover Camada**, a camada; com ferramenta de seleção, só
  o contorno da seleção. Toques com menos de 1 s entre eles são um passo de desfazer só; numa sala do
  Draw Coop, um por toque. Com pincel, as setas não fazem nada.
  As teclas são atalhos editáveis em Preferências → Atalhos.
- A reta com `Shift` (do último ponto até o clique) e a guia dela só existem com ferramenta de
  pincel, nunca durante transformar, mover ou pan.
