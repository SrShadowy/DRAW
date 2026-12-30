# 10 — Camadas e mesclagem

- **Tipos**: raster, Linework (vetorial) e pasta.
- **Por camada**: opacidade, modo de mesclagem, visibilidade, bloqueio, travar transparência, grupo
  de recorte, camada de referência (para o balde), cor da camada e etiqueta de cor.
- Mudar opacidade ou modo só recompõe a imagem; os pixels da camada não são tocados.
- **Arrastar no painel**: soltar no meio da linha de uma pasta põe dentro dela (a linha fica contornada). O quarto
  de cima da linha da pasta e o quarto de baixo da última camada dela (ou da própria pasta, recolhida) ficam fora:
  é assim que se solta entre duas pastas. O recuo da marca vermelha mostra o nível. A pasta leva tudo o que tem
  dentro, e o gesto inteiro é um passo do desfazer.
- **Grupos (pastas)**: ocultar um grupo esconde tudo o que está dentro dele, em qualquer
  profundidade (grupo dentro de grupo), no canvas, na exportação e no conta-gotas. O olho de cada
  camada de dentro não muda: mostrar o grupo devolve tudo como estava. A opacidade vale em cadeia:
  a da camada multiplicada pela de cada grupo acima dela (o grupo isolado aplica a dele ao conjunto).
- Com a transparência travada, a pintura muda a cor, mas não o alfa.
- **Modo da pasta**: a pasta nasce em **Passar através** (as camadas de dentro misturam direto com o que
  está embaixo dela). Escolher qualquer outro modo, Normal inclusive, **isola** a pasta: ela é composta
  sozinha e o resultado entra com o modo e a opacidade dela, então um Multiplicar dentro não alcança o
  que está fora. Cada escolha é um passo de desfazer e vale na sala.
- **Recorte (Corte)**: a camada só aparece onde a base tem pintura. A base é a camada não recortada logo
  abaixo, na mesma pasta; se logo abaixo há uma pasta com camadas, a base é o conjunto dela. As recortadas
  mantêm a transparência da base: opacidade e máscara da base valem para todas elas.
- **Contorno** (barra de propriedades da camada): efeito vivo, os pixels não mudam. Numa camada,
  contorna o que ela desenha (com máscara e corte já aplicados); numa pasta, contorna o conjunto,
  então traços que se cruzam viram uma forma só com uma borda por fora. Largura, cor, dureza e
  opacidade. A borda fica por baixo da camada; o modo e a opacidade da camada valem para as duas
  juntas. Camada contornada dentro de pasta contornada: a pasta contorna o resultado. Vai no `.draw`,
  no coop e no desfazer. O "contorno do traço" do pincel é outra coisa: grava a borda nos pixels de
  cada traço.
- **Mesclar abaixo**: a camada recortada entra só onde a de baixo tem tinta; o que o recorte escondia não
  volta. Duas recortadas na mesma base viram uma recortada. Pasta (em cima ou embaixo) e Linework embaixo
  não mesclam: nada acontece. A camada que sobra fica em 100% e sem cor de camada: o que a opacidade e a cor
  de cada uma mostravam vai para os pixels. O modo de mesclagem da de baixo continua.
- **Mesclar visíveis** e **Achatar imagem** (menu Camadas): juntam o que aparece numa camada
  raster nova, no topo, com a mesma imagem de antes (modos de mesclagem, opacidade, recorte,
  máscaras e grupos entram; Linework vira pixels). Mesclar visíveis deixa as camadas ocultas onde
  estavam; Achatar as descarta e sobra uma camada só. Um passo de desfazer devolve tudo. Numa sala
  do Draw Coop o anfitrião faz a operação para todos, se quem pediu pode editar todas as camadas
  que sairiam (a camada nova é dela); fora isso, recusa. Na sala não entra no desfazer.
- **Máscara de camada** (camada raster, Linework e pasta): esconde partes da camada sem apagar os pixels. A
  máscara guarda quanto esconde; camada sem nada pintado na máscara aparece inteira.
  - Pelo menu de contexto da camada, em "Máscara de Camada": criar mostrando tudo, escondendo tudo
    ou da seleção (esconde o que está fora dela); desativar e ativar; inverter; esconder ou mostrar
    a seleção; selecionar o que aparece; aplicar (une à camada: apaga de verdade o que ela esconde)
    e excluir.
  - A linha da camada mostra a miniatura da máscara (branco mostra, preto esconde). Clicar nela
    escolhe onde o pincel pinta, com moldura azul quando é na máscara; Shift+clique desativa ou
    ativa (X vermelho); Alt+clique mostra só a máscara.
  - Na máscara vale o valor da cor: **preto esconde, branco revela, cinza deixa meio à mostra**; a
    borracha revela. Balde, degradê, preencher e limpar seleção seguem a mesma regra, e a região do
    balde continua saindo do desenho. A forma automática também vale na máscara.
  - Com a máscara como alvo de pintura, a roda de cores vira um seletor de tons de cinza: só o
    valor importa (topo branco, base preto), também nos atalhos de cor. Ao voltar para os pixels, as
    cores de antes voltam: o tom escolhido na máscara fica nela.
  - Com o pincel na máscara, o que ela esconde aparece em vermelho no canvas. O menu Visualização
    oculta o vermelho (`Ctrl+Shift+M`; a escolha é lembrada ao reabrir) ou troca o desenho pela máscara em cinza (`Ctrl+Alt+M`). É
    só vista: não vai para o arquivo nem para a exportação.
  - Desativada, a camada aparece inteira e a máscara fica guardada. O estado vai no `.draw` e no
    `.psd`; mesclar abaixo ignora a máscara desativada.
  - Mover leva a máscara junto; mesclar abaixo leva as máscaras em conta; o conta-gotas não lê o
    que está escondido. Cada operação é um passo de desfazer.
  - O Ctrl+T leva a máscara junto, e a prévia já esconde o que ela esconde.
  - A máscara de uma **pasta** esconde tudo o que está dentro. Numa pasta isolada ou com contorno, a borda segue o
    que sobrou à mostra. Mover ou transformar a pasta leva a máscara dela; pasta não tem "unir".
  - Numa camada **Linework**, com a máscara como alvo aparecem as ferramentas comuns de pintura; nos traços,
    as de vetor. Editar os traços não mexe na máscara, e também não há "unir".
  - Numa sala do Draw Coop vale tudo isso, para quem pode editar a camada, e todos veem o resultado.
    Pintar na camada ou na máscara, o vermelho e "só a máscara" são de cada um. Excluir ou unir a
    máscara que outro acabou de pintar é recusado. Todos precisam da mesma versão.
- **Modos de mesclagem** (`BlendMode` em `core/layers/layer.hpp`): Normal, Multiplicar, Tela, Sobrepor,
  Luminosidade (adição), Sombra, Cor, Limiar 1 bit, Escurecer, Clarear, Subexposição de cor,
  Superexposição de cor, Luz direta, Luz suave, Diferença, Luz linear, Matiz, Saturação, Luminância (só o
  brilho; a "Luminosidade" do Krita e do Photoshop), Cor mais escura, Cor mais clara, Exclusão, Luz
  brilhante, Luz do pino, Mistura sólida, Subtrair, Dividir e Dissolver (a transparência vira pontos
  opacos, sempre nos mesmos lugares). As fórmulas estão em
  `core/effects/blend_modes.hpp` e `blend_pixel_math.hpp`.
