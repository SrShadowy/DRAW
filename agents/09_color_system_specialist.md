# 09 — Cores e mistura

- **Roda de cores**: anel de matiz e quadrado de saturação (horizontal) e valor (vertical), além do
  campo hexadecimal.
- **Formato do seletor** (botão ▾ ao lado do hexadecimal ou botão direito na roda): *Anel e
  quadrado* (padrão), *Triângulo* (anel de matiz; vértices matiz à direita, branco em cima, preto
  embaixo), *Esfera cromática* (matiz no ângulo, saturação no raio, barra de valor ao lado) e
  *Quadrado* (saturação × valor com barra de matiz). Trocar de formato não muda a cor; a escolha
  fica guardada entre aberturas.
- Os **controles deslizantes** (RGB e HSV) ficam debaixo da roda, na mesma aba. Branco, cinza e
  preto não têm matiz (e o preto não tem saturação): nesses casos os sliders H e S ficam onde a
  pessoa pôs, em vez de voltar para 0.
- **Cor pelo teclado**: seis ações de atalho (matiz, saturação e brilho, para cima e para baixo)
  andam a cor ativa em passos de 5° ou 5%. Não têm tecla de fábrica: escolhe-se em Preferências →
  Atalhos. A roda não recebe foco de teclado, para não tirar os atalhos do canvas.
- **Cores recentes** (até 24; a mais nova na frente): entram as cores escolhidas na roda, nos sliders,
  no hexadecimal, pelo teclado e no rascunho, além das do conta-gotas, da janela de referência e das
  amostras. Arrastar anota só a cor em que a mão parou. Quem acerta a cor aos poucos não enche a
  lista: a escolha seguinte substitui a anterior, até pintar com ela ou ficar 2 s nela
  (`ui/color/recent_color_tracker.*`). Pintar com uma cor que não está na lista também a anota.
  Transparente não entra, e escolher num seletor uma cor que já está lá não a muda de lugar; clicar
  na amostra ou usar o conta-gotas a põe na frente.
- As recentes são uma **aba do painel de cor** que se destaca: o botão na aba (ou Visualização →
  Painéis → Cores recentes) a transforma num painel próprio, que se arrasta, encaixa, empilha em
  abas ou fica solto. Fechar o painel a devolve como aba. As amostras ocupam a largura que houver.
- Há **cor principal, secundária e transparente**; `X` troca as duas cores.
- Com a **cor transparente**, o pincel apaga com a própria ponta, tamanho, densidade e textura
  (modos Cor, Pincel, Aquarela e Marcador seguem o caminho da borracha; a caneta binária apaga sem
  borda suave). Dedo e desfoque não mudam. O pincel escolhido continua o mesmo no painel.
  Enquanto o pincel está apagando assim, o anel do cursor fica **tracejado**.
- Roda, controles deslizantes, paleta e rascunho ficam sincronizados com a cor do pincel.
- **Rascunho**: o botão esquerdo pinta, o direito captura a cor.
- **Mistura de tinta** nos pincéis: *Normal*, *Perceptual* ou *Pigmento* (`brush/color_mix.*`). Mais
  detalhes no fim da [ficha 15](15_smudge_finger_spec.md).

## Degradê (F55)

- As Propriedades [Gradiente] têm a lista de presets, a barra e a cor escolhida. Mudar qualquer coisa já vale
  para o próximo degradê.
- **Formato**: *Linear* vai do começo ao fim do arraste; *Radial* abre em círculo a partir do começo dele, com o
  alcance desenhado durante o arraste. Trocar de preset não muda o formato.
- **Barra**: clicar põe outra cor, arrastar um marcador muda a posição, dois cliques abrem a cor. De 2 a 16.
- Cada ponto usa uma cor **própria**, a **principal** ou a **secundária** (as duas acompanham o seletor), e tem
  opacidade. Com algum ponto translúcido o degradê entra por cima da pintura; sem nenhum, troca a área.
- **Salvar…** guarda na lista; salvar com o mesmo nome troca o preset. Os de fábrica não se apagam.
- Os presets da pessoa vão no pacote exportado de pincéis (`.drawbrushes`) e voltam ao importar.

## Conta-gotas

- É um só: com ele na mão (ou com a tecla temporária), clicar no canvas ou numa imagem do quadro de
  **Referências** pega a cor. Arrastar mostra a cor ao vivo; soltar escolhe. Os quadros (um por aba) voltam como estavam ao reabrir o programa.
  Vale também nas referências soltas em volta do desenho, que voltam com o arquivo.
  Pôr uma referência solta tira ela do quadro (e vice-versa). "Ver em Quatro Tons" vale para o desenho e as referências, sem mexer na pintura.
- **Bolinha da cor em uso**: no pé das ferramentas, nas interfaces por zonas (`interface/color_chip.cpp`). O clique abre uma roda ao lado, espelho da do painel Cor; sem altura na coluna, ela some antes dos nomes.
- **Lupa**: com a ferramenta na mão (ou a tecla temporária segurada), um círculo acompanha a ponta com os pixels ampliados.
  O do meio é o que será escolhido; no anel, a cor nova fica em cima e a atual embaixo, com o código logo abaixo. No canvas,
  segue o giro e o espelho da vista. Some fora da folha. Liga e desliga em "Lupa ao escolher a cor", no menu da roda.
