# 10 — Camadas e mesclagem

- **Tipos**: raster, Linework (vetorial) e pasta.
- **Por camada**: opacidade, modo de mesclagem, visibilidade, bloqueio, travar transparência, grupo
  de recorte, camada de referência (para o balde), cor da camada e etiqueta de cor.
- Mudar opacidade ou modo só recompõe a imagem; os pixels da camada não são tocados.
- **Grupos (pastas)**: ocultar um grupo esconde tudo o que está dentro dele, em qualquer
  profundidade (grupo dentro de grupo), no canvas, na exportação e no conta-gotas. O olho de cada
  camada de dentro não muda: mostrar o grupo devolve tudo como estava. A opacidade vale em cadeia:
  a da camada multiplicada pela de cada grupo acima dela.
- Com a transparência travada, a pintura muda a cor, mas não o alfa.
- **Contorno** (barra de propriedades da camada): efeito vivo, os pixels não mudam. Numa camada,
  contorna o que ela desenha (com máscara e corte já aplicados); numa pasta, contorna o conjunto,
  então traços que se cruzam viram uma forma só com uma borda por fora. Largura, cor, dureza e
  opacidade. A borda fica por baixo da camada; o modo e a opacidade da camada valem para as duas
  juntas. Camada contornada dentro de pasta contornada: a pasta contorna o resultado. Vai no `.draw`,
  no coop e no desfazer. O "contorno do traço" do pincel é outra coisa: grava a borda nos pixels de
  cada traço.
- **Mesclar visíveis** e **Achatar imagem** (menu Camadas): juntam o que aparece numa camada
  raster nova, no topo, com a mesma imagem de antes (modos de mesclagem, opacidade, recorte,
  máscaras e grupos entram; Linework vira pixels). Mesclar visíveis deixa as camadas ocultas onde
  estavam; Achatar as descarta e sobra uma camada só. Um passo de desfazer devolve tudo. Numa sala
  do Draw Coop o anfitrião faz a operação para todos, se quem pediu pode editar todas as camadas
  que sairiam (a camada nova é dela); fora isso, recusa. Na sala não entra no desfazer.
- **Máscara de camada** (só camada raster): esconde partes da camada sem apagar os pixels. A
  máscara guarda quanto esconde; camada sem nada pintado na máscara aparece inteira.
  - Pelo menu de contexto da camada: Criar Máscara (tudo à mostra), Criar Máscara da Seleção
    (esconde o que está fora da seleção), Aplicar (apaga de verdade o que ela esconde) e Excluir.
  - A linha da camada mostra o botão da máscara. Clicar nele escolhe onde o pincel pinta: na
    máscara ou nos pixels. Na máscara, **o pincel esconde e a borracha devolve**.
  - Mover leva a máscara junto; mesclar abaixo leva as máscaras em conta; o conta-gotas não lê o
    que está escondido. Cada operação é um passo de desfazer.
  - Ainda não: máscara em sala do Draw Coop, no Ctrl+T, em pasta ou Linework; balde e degradê na
    máscara; desativar a máscara por um instante.
- **Modos de mesclagem** (`BlendMode` em `core/layers/layer.hpp`): Normal, Multiplicar, Tela, Sobrepor,
  Luminosidade (adição), Sombra, Cor, Limiar 1 bit, Escurecer, Clarear, Subexposição de cor,
  Superexposição de cor, Luz direta, Luz suave e Diferença. As fórmulas estão em
  `core/effects/blend_modes.hpp`.
