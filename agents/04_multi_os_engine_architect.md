# 04 — Motor e plataformas

- **C++20 + Qt 6 Widgets**, com compilação para Linux e Windows.
- O motor (`core/`, `brush/`, `render/`, `io/`) não depende de Qt.
- A composição é feita na CPU, por ladrilho; a tela é desenhada com `QPainter`.
- O canvas é uma **grade esparsa de ladrilhos de 256×256 pixels** (`core/tile.hpp`): área vazia não
  gasta memória de pixels.
- A mesa digitalizadora chega pelo `QTabletEvent` do Qt.

Visão geral em [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md).
