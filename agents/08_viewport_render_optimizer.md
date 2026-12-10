# 08 — Viewport e redesenho

- **Documento e vista são coisas separadas.** Zoom, deslocamento, rotação e espelhamento são só
  transformações na hora de desenhar; nunca alteram os pixels.
- **Redesenho parcial**: durante o traço, só os ladrilhos sujos são recompostos.
- A posição da caneta é convertida da tela para o canvas em ponto flutuante.
- O ladrilho é buscado uma vez por bloco; nunca `GetTile`/`GetPixel` dentro do laço de pixels.
- O **Navegador** mostra uma miniatura de até 192 px e permite deslocar a vista por ela.
