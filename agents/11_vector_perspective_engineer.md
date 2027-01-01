# 11 — Linework (traço vetorial)

Na camada Linework, o traço continua editável depois de desenhado.

- Cada traço é uma lista de **nós** com posição, pressão (0 a 2), espessura e cor.
- A curva passa pelos nós (Catmull-Rom) ou os liga por retas. A direção em cada nó sai dos vizinhos; perto de um
  corte ou de um nó posto no meio da linha ela fica fixa, para a curva não mudar.
- **Ferramentas**: caneta, curva, linha, editar nós, pressão, espessura, cor e borracha.
- Os pixels da camada são gerados a partir do modelo; ferramentas raster não pintam nela (só na máscara dela, ver `agents/10`).
- **Curva e linha**: cada clique põe um nó. Na curva, arrastar antes de soltar curva a linha naquele nó. Terminam
  com `Enter`, duplo clique ou dois toques da caneta no mesmo lugar; tocar no primeiro nó (com três ou mais) fecha a
  forma.
- **Alças de curva**: em Editar nós, o nó clicado mostra uma alça de cada lado. Arrastar uma gira a outra junto;
  com `Ctrl`, só ela se move. Duplo clique (ou dois toques) no nó troca entre quina e curva. Traço de retas não tem alças.
- **Editar nós**: arrastar um nó o leva; arrastar a linha a puxa por um nó novo, criado ali; `Shift` + arrastar
  move o traço inteiro. `Ctrl`+clique num nó o apaga; na linha, corta o traço naquele ponto (o X vermelho mostra
  onde). O nó novo e o corte não mudam a forma da curva.
- **Borracha** (escolha no painel): apaga o traço inteiro; o pedaço entre dois nós; ou só onde ela passar, com
  tamanho próprio. Segurar `Ctrl` troca entre o traço inteiro e só onde passar naquele gesto, e o destaque
  vermelho acompanha. O programa lembra o modo e o tamanho. O traço cortado vira dois, que ficam na mesma altura em relação aos outros.
- **Mover, setas e Ctrl+T** levam os nós, sem borrar; a espessura acompanha a escala. Com seleção, o Ctrl+T leva
  inteiros os traços que têm algum nó dentro dela.
- **Desfazer**: cada traço, edição de nó ou passada de borracha é um passo. Com uma curva ou
  linha em andamento (nós clicados, antes do Enter), o desfazer tira o último nó clicado e não
  mexe no que já foi desenhado; sem nós pendentes, volta a desfazer o documento.
- O `.draw` guarda o modelo vetorial (uma versão antiga do programa abre o traço cortado, com a curva um pouco
  diferente perto do corte); o `.sai2` recebe só os pixels.

## Régua e perspectiva (guia do traço)

A ferramenta **Régua** define uma guia que prende os traços de pincel. A guia é só da tela: não
entra no documento, no desfazer nem no arquivo.

- **Tipos** (Propriedades [Régua]): Desligada, Régua reta, Régua livre, Elipse, Curva,
  Perspectiva de 1, 2 ou 3 pontos.
- **Várias réguas**: cada arraste no vazio cria mais uma, e elas podem ser de tipos diferentes. Cada traço segue a
  mais próxima de onde começa, até o fim. Pegar numa a escolhe (fica mais forte no desenho), e a lista de tipos passa
  a mostrar o dela; trocar entre reta e livre muda a escolhida, e os outros tipos valem para a próxima.
- **Excluir**: clique direito na régua, com a ferramenta Régua, ou os botões "Excluir Régua" e "Excluir Todas" (também
  na setinha da Guia). Não há desfazer para isso. Desligar a guia ou usar a perspectiva só esconde as réguas.
- **Desenhar a régua**: arrastar no canvas. As pontas são alças que giram e esticam; arrastar pelo
  corpo move a régua inteira. `Shift` prende o ângulo de 15 em 15 graus.
- **Régua reta**: os traços correm paralelos à régua, a partir do ponto onde começaram.
- **Régua livre**: os traços correm em cima da régua, onde ela foi posta, comecem onde começarem.
- **Elipse**: arrastar de canto a canto a desenha; `Shift` faz um círculo. As quatro alças do contorno esticam e
  giram (`Shift` prende o giro de 15 em 15 graus); o meio e o contorno movem. O traço corre sobre ela.
- **Curva**: arrastar de ponta a ponta cria uma linha com três pontos; puxar um ponto a entorta e a linha move
  tudo. Com ela já escolhida, clicar na linha cria um ponto; clicar num ponto de dentro o tira (as pontas ficam). O traço corre sobre ela.
- Na elipse e na curva o traço percorre a guia inteira entre um evento e outro, sem cortar caminho. O estabilizador
  fica desligado nesse traço e a forma automática não entra.
- **Perspectiva**: os pontos de fuga se arrastam com a Régua (clicar longe faz o mais próximo pular
  para lá) e podem ficar fora da folha. Cada traço segue a linha de fuga mais alinhada com o
  movimento; a direção é escolhida nos primeiros pixels e não muda até o traço acabar. Com um
  ponto vale também horizontal e vertical; com dois, a perpendicular ao horizonte.
- Só traço de pincel encaixa. Linework, reta com `Shift`, balde e seleção ignoram a guia.
- "Ligar/desligar guia do traço" é atalho editável (sem tecla de fábrica) e devolve o último tipo.

## Réguas nas bordas, linhas-guia e margens (F41h, F41i)

Em Visualização → Réguas e Guias. São referência na tela: não mudam pixels, não entram no histórico nem na
imagem exportada, e não prendem o traço do pincel (isso é da ferramenta Régua).

- **Réguas** em cima e à esquerda do canvas, em pixels, com um marcador onde está o ponteiro (`Ctrl+R`).
- **Linhas-guia**: puxar da régua de cima cria uma deitada; da esquerda, uma em pé. Com Mover ou Régua, arrastar
  a guia muda o lugar e soltar fora do canvas a apaga; `Esc` no meio devolve. A posição aparece no arraste.
- **Meio da folha**: arrastando uma guia, dois riscos laranja nas bordas marcam o meio. A até 8 px de tela ela
  trava ali, fica laranja e mais grossa, e a posição diz "meio da folha". Com o encaixe desligado não trava.
- **Guia que vira régua**: com Mover ou Régua, o clique direito na guia oferece "Transformar em Régua" e "Excluir
  Guia". A guia sai da lista e vira mais uma régua livre, onde o traço corre.
- O menu mostra e esconde, trava, cria no centro e limpa. Puxar uma guia nova com elas escondidas as mostra.
- **Encaixe** (dá para desligar): seleção retangular, recorte, Formas, mover e Ctrl+T encostam na guia ou na
  margem a até 8 px de tela. Guia escondida não puxa.
- **Margens**: medida por lado em px, mm ou cm, e a sangria. Com sangria aparecem duas linhas, o corte e a área
  dentro das margens; a borda da folha é a sangria. Há modelos prontos, e a pessoa salva os dela com nome.
- Cada documento aberto tem as suas. Elas acompanham o desenho quando a folha é recortada, girada ou muda de
  tamanho; fechar o documento as perde.

## Simetria do traço

Na mesma seção Propriedades [Régua]. Cada traço de pincel é repetido em volta de um centro, e o
gesto inteiro é um passo de desfazer.

- **Modos**: Desligada, Espelho esquerda ↔ direita, Espelho cima ↔ baixo, Quatro cantos, Radial
  (2 a 16 traços), Espelho livre e Linhas soltas.
- **Espelho livre**: de 1 a 8 linhas de espelho pelo centro, em qualquer ângulo. Com a Régua, o
  anel sobre a primeira linha gira todas (`Shift`: de 15 em 15 graus); o painel tem "Linhas" e
  "Ângulo". Uma linha em pé é o espelho esquerda ↔ direita; N linhas dão 2N traços.
- **Linhas soltas**: até 15 linhas de espelho, cada uma com seu lugar e ângulo. Cada uma copia só o traço
  original, sem cópia de cópia. O modo começa com uma em pé no meio da folha. Com a Régua, o ponto do meio move a
  linha e o anel a gira (`Shift`: de 15 em 15 graus); arrastar no vazio desenha mais uma, se a guia estiver
  desligada (com ela ligada, o arraste é da régua). A de alça cheia é a escolhida. "Nova Linha" e "Excluir Linha"
  ficam no painel e na setinha da Simetria, e o clique direito na linha a exclui. Tirar a última desliga a simetria.
  Ao trocar de documento, as linhas ficam no mesmo lugar em relação ao meio da folha.
- Nos outros modos, o centro nasce no meio da folha; com a Régua, arrasta-se o ponto do centro. Ao trocar de
  documento ele volta ao meio.
- Combina com a régua e a perspectiva: o traço é encaixado e depois copiado.
- "Ligar/desligar simetria do traço" é atalho editável (sem tecla de fábrica) e devolve o último
  modo.
- Em sala do Draw Coop a simetria vale (F41f, 2026-12-17): o traço vai para a sala com as cópias, o
  anfitrião refaz o original e cada cópia na mesma ordem, e os dois lados terminam com os mesmos
  pixels. O `Ctrl+Z` da sala tira o gesto inteiro. Quem assiste vê, durante o traço, a linha do
  original e a de cada cópia. Todos na sala precisam da mesma versão do programa (protocolo 17).
- Com simetria ligada não há forma automática.
- A reta com `Shift` (do último ponto até o clique) também sai em todas as cópias; a reta e as
  cópias dela são um passo de desfazer, "Linha Reta" (pedido de 2026-12-17; antes só a original
  saía).

## Formas (F54)

- Ferramenta **Formas** na barra da esquerda: linha, retângulo, retângulo arredondado, elipse, triângulo,
  losango, polígono, estrela (3 a 24 lados ou pontas), seta e coração. Arrastar mostra a prévia e soltar
  desenha com o **último pincel usado** (a borracha não conta); um passo de desfazer. Clique sem arrastar não
  desenha; Esc ou trocar de ferramenta larga o arraste.
- **Pintar**: contorno; preenchimento (cor principal); ou os dois, com o preenchimento na cor secundária.
- A tecla de manter a proporção (Shift) faz quadrado, círculo e forma regular, ou linha e seta de 15 em 15 graus.
  Arrastar para cima deixa triângulo, polígono, estrela e coração de cabeça para baixo. "Começar pelo
  centro" fica no painel.
- Vale com simetria, seleção, máscara e na sala do Draw Coop. Camada Linework e pasta recebem formas só na máscara delas.
