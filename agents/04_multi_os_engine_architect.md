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
- **Queda do programa** (`core/base/crash_log`): o motivo vai para o `draw.log`, tag `Crash`: exceção não
  tratada (falta de memória inclusive), abort e, no Windows, falha de acesso, com a pilha
  já com os nomes das funções (tabela de símbolos do MinGW no próprio `.exe`; DLL do sistema e driver
  saem só com o deslocamento), thread, registradores, memória e módulos carregados. Por isso o pacote
  nunca passa por `strip --strip-all`. Log que para sem essa linha = processo encerrado por fora (driver, Gerenciador de Tarefas) ou na hora pelo
  Windows (fail fast): a abertura seguinte avisa e guarda aquele log em `draw.queda.log`.
- **`thread_local` com destrutor é proibido** (`std::vector`, `unique_ptr`): no MinGW 13 do kit do Qt ele
  corrompe a memória quando a thread termina. Use `ThreadScratch` (`core/base/thread_scratch.hpp`).

Visão geral em [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md).
