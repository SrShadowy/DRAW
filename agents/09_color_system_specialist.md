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
- Há **cor principal, secundária e transparente**; `X` troca as duas cores.
- Com a **cor transparente**, o pincel apaga com a própria ponta, tamanho, densidade e textura
  (modos Cor, Pincel, Aquarela e Marcador seguem o caminho da borracha; a caneta binária apaga sem
  borda suave). Dedo e desfoque não mudam. O pincel escolhido continua o mesmo no painel.
  Enquanto o pincel está apagando assim, o anel do cursor fica **tracejado**.
- Roda, controles deslizantes, paleta e rascunho ficam sincronizados com a cor do pincel.
- **Rascunho**: o botão esquerdo pinta, o direito captura a cor.
- **Mistura de tinta** nos pincéis: *Normal*, *Perceptual* ou *Pigmento* (`brush/color_mix.*`). Mais
  detalhes no fim da [ficha 15](15_smudge_finger_spec.md).
