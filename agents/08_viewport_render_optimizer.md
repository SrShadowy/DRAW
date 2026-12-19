# 08 — Viewport e redesenho

- **Documento e vista são coisas separadas.** Zoom, deslocamento, rotação e espelhamento são só
  transformações na hora de desenhar; nunca alteram os pixels.
- **Redesenho parcial**: durante o traço, só os ladrilhos sujos são recompostos.
- **Traço pesado**: quando o pincel é mais lento que a caneta (pincel gigante, ou muitos eventos
  acumulados), a tela mostra o que já foi pintado a cada ~33 ms, sem esperar o traço acabar, e os
  movimentos seguintes da caneta ficam guardados numa fila, pintada em fatias de 12 ms. O traço
  aparece atrasado em relação à caneta, nunca diferente: os pontos, a ordem, o desfazer e a sala
  são os mesmos. A janela continua respondendo; qualquer outra entrada (tecla, clique, roda,
  desfazer, troca de ferramenta) espera o traço guardado terminar antes de agir. Soltar a caneta
  não interrompe: o traço termina de ser pintado. O anel do cursor fica na caneta, não no ponto
  já pintado. Com um carimbo de folha inteira o intervalo
  entre repinturas é o tempo de um carimbo. Em sala do Draw Coop não há fila. A fila liga e
  desliga em Preferências ("Em traço pesado, não prender o cursor nem a janela"; de fábrica,
  ligada): desligada, cada movimento é pintado na hora e o cursor e a janela esperam o traço.
- **Salvamento automático** só roda com o canvas parado: no meio de um traço (ou de uma pincelada
  ainda sendo calculada) ele espera e tenta de novo em seguida.
- A posição da caneta é convertida da tela para o canvas em ponto flutuante.
- O ladrilho é buscado uma vez por bloco; nunca `GetTile`/`GetPixel` dentro do laço de pixels.
- O **Navegador** mostra uma miniatura de até 192 px e permite deslocar a vista por ela.
