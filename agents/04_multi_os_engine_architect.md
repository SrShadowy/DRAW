# 04 — Motor e plataformas

- **C++20 + Qt 6 Widgets**, com compilação para Linux e Windows.
- O motor (`core/`, `brush/`, `render/`, `io/`) não depende de Qt.
- A composição é feita na CPU, por ladrilho; a tela é desenhada com `QPainter`.
- O canvas é uma **grade esparsa de ladrilhos de 256×256 pixels** (`core/tiles/tile.hpp`): área vazia não
  gasta memória de pixels.
- A mesa digitalizadora chega pelo `QTabletEvent` do Qt.
- Só caneta e mouse pintam. Dedo e palma na tela de toque (Windows Ink) não pintam nem clicam no
  canvas, e a cópia de mouse que a caneta gera depois do tablet é ignorada; touchpad de notebook é
  mouse. No Windows a janela do canvas desliga o retorno visual e os gestos do Ink (pressionar e
  segurar, flicks). Diagnóstico de entrada: `DRAW_INPUT_LOG=1` → Ver Logs, tag `Entrada`.

Visão geral em [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md).
