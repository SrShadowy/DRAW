# 08 — Viewport e redesenho

- **Documento e vista são coisas separadas.** Zoom, deslocamento, rotação e espelhamento são só
  transformações na hora de desenhar; nunca alteram os pixels.
- **Redesenho parcial**: durante o traço, só os ladrilhos sujos são recompostos.
- **Traço pesado**: quando o pincel é mais lento que a caneta (pincel gigante, ou muitos eventos
  acumulados), a tela mostra o que já foi pintado a cada ~33 ms, sem esperar o traço acabar. O
  traço aparece atrasado em relação à caneta, nunca diferente: os pontos, a ordem, o desfazer e a
  sala são os mesmos. Com um carimbo de folha inteira o intervalo é o tempo de um carimbo. Painéis
  e menus só respondem quando o traço alcança a caneta.
- A posição da caneta é convertida da tela para o canvas em ponto flutuante.
- O ladrilho é buscado uma vez por bloco; nunca `GetTile`/`GetPixel` dentro do laço de pixels.
- O **Navegador** mostra uma miniatura de até 192 px e permite deslocar a vista por ela.
