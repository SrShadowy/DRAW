<div align="center">

# 🎨 DRAW

[English](README.md) · **Português (Brasil)**

**Estúdio de pintura digital leve, em C++20 e Qt 6, inspirado na leveza do Paint Tool SAI.**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg?style=flat-square&logo=c%2B%2B)](https://en.cppreference.com/w/cpp/20)
[![Qt 6](https://img.shields.io/badge/Qt-6.x-green.svg?style=flat-square&logo=qt)](https://www.qt.io/)
[![Platform](https://img.shields.io/badge/Platform-Linux%20%7C%20Windows-lightgrey.svg?style=flat-square)](#️-como-compilar-e-executar)
[![Código próprio](https://img.shields.io/badge/C%C3%B3digo-pr%C3%B3prio-brightgreen.svg?style=flat-square)](docs/CLEANROOM_POLICY.md)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg?style=flat-square)](LICENSE)

<br/>

<img src="docs/prints/principal.png" alt="Janela principal do DRAW com uma pintura aberta" width="900" />

</div>

---

## 🌟 Sobre o Projeto

O **DRAW** é um software livre de ilustração e pintura digital. A meta é dar ao artista agilidade, leveza e resposta de traço imediata, rodando nativamente em **Linux** e **Windows**, inclusive em máquinas modestas. A inspiração de uso é o **Paint Tool SAI**; o programa, o motor e os recursos são próprios.

O motor de pintura é próprio, escrito em **C++20** e separado da interface em **Qt 6**. O projeto segue uma política de **implementação independente** ([`docs/CLEANROOM_POLICY.md`](docs/CLEANROOM_POLICY.md)).

---

## 🖼️ O programa em imagens

<div align="center">
<img src="docs/prints/pintura_em_rede.png" alt="Duas pessoas pintando no mesmo canvas pelo Draw Coop" width="760" />
<p><em>Eu e o Vavakin rabiscando na mesma folha, quando terminei as primeiras etapas do coop. A menina de cabelo azul é dos dois: eu desenhei e fiz a cor base, ele pintou os detalhes, como os da camisa.</em></p>
</div>

A ilustração dos prints abaixo foi pintada pelo próprio motor de pincéis do DRAW (aerógrafo, óleo, marcador e caneta, em dez camadas). As imagens ficam em [`docs/prints/`](docs/prints/).

| Vista ampliada e girada, com o navegador | Vista em preto e branco para conferir valores |
|---|---|
| <img src="docs/prints/vista_girada.png" alt="Vista ampliada a 200% e girada, com o painel Navegador" width="440" /> | <img src="docs/prints/vista_preto_e_branco.png" alt="A mesma pintura na vista em preto e branco" width="440" /> |

<div align="center">
<img src="docs/prints/editor_pincel.png" alt="Editor de pincel com a área de teste" width="760" />
<p><em>Editor de pincel: a área de teste usa o mesmo motor do canvas.</em></p>
</div>

<div align="center">
<img src="docs/prints/pintura_em_rede_2.png" alt="Canvas pintado em rede, com uma personagem de asas, rabiscos e a Sumi" width="760" />
<p><em>Outro dia, com a Ana: ela fez a Morrigan, de Darkstalkers, e eu pintei a Sumi, a mascote do DRAW. A cara da Morrigan fui eu que zoei.</em></p>
</div>

---

## ✨ O que o DRAW faz

**Pincéis**
- Caneta, pincel, aquarela, aerógrafo, marcador, borracha, desfoque e dedo (borrão), além de óleo com mistura de pigmento.
- Estabilizador de traço em vários níveis, pressão e inclinação da caneta digitalizadora.
- Editor de pincel com ponta, textura e sensores, e área de teste ao vivo.
- Importação de pincéis do Photoshop (`.abr`), GIMP (`.gbr`, `.gih`) e Krita.
- Pincéis favoritos na barra, com atalho próprio e um ícone que você mesmo pode desenhar.
- Biblioteca de texturas compartilhadas.

**Camadas e cor**
- Camadas com 28 modos de mesclagem, opacidade, recorte, máscara (também em pasta), pastas e cor de camada.
- Camadas vetoriais de traço (*Linework*) com nós editáveis.
- Roda de cores HSV, sliders, paletas com nome, cores recentes e uma área de rascunho para misturar tinta.

**Ferramentas**
- Seleção (retângulo, laço, varinha mágica), transformação livre, liquify, recorte e degradê com várias cores.
- Formas: linha, retângulo, elipse, triângulo, polígono, estrela, seta, coração e outras.
- Conta-gotas com lupa, no canvas e nas referências.
- Simetria: espelho, radial ou linhas de espelho soltas, cada uma com seu lugar e ângulo.
- Réguas que o traço segue: reta (traços paralelos ou em cima dela), elipse e curva. Dá para pôr várias, e o traço segue a mais próxima.
- Guias de perspectiva com 1, 2 ou 3 pontos de fuga.
- Réguas nas bordas do canvas, linhas-guia e margens da folha, com encaixe das ferramentas.
- Balde com fechamento de vãos, camada de referência e preenchimento por arraste.
- Forma automática: segure a caneta no fim do traço e ele vira reta, elipse, retângulo ou triângulo.
- Filtros: desfoque gaussiano, matiz/saturação e brilho/contraste.

**Vista e interface**
- Zoom, giro e espelho da vista, navegador e vista em preto e branco.
- Quadro de referências em abas, com biblioteca guardada; elas também podem ficar soltas em volta do desenho, com notas, recorte, espelho e preto e branco.
- Quatro interfaces (Clássico, Estúdio, Essencial e Imersivo), temas escuro e claro, e um criador para montar a sua.
- Várias abas de documento, canvas destacável em janela própria e TAB para esconder os painéis.
- Atalhos personalizáveis, perfis de layout e editor de tema.

**Arquivos**
- Formato nativo **`.draw`**, com salvamento automático.
- Leitura e escrita de **`.sai2`**, **`.psd`** e **`.psb`**; leitura de **`.kra`** e do **`.sai`** legado. O DRAW avisa o que cada formato não guarda; no `.sai2`, por exemplo, a máscara sai já aplicada.
- Importação de PNG, JPEG, BMP e WebP; exportação em PNG, JPEG, BMP e PDF.

**Draw Coop**
- Pintura colaborativa em rede local ou VPN (Tailscale, Radmin, Hamachi), com um participante como host.
- Quem cai da conexão volta para a mesma sessão sem perder o que pintou.

---

## 🏛️ Visão da Arquitetura

Todo o código fica em [`Program/`](Program/); o que roda no programa está em [`Program/src/`](Program/src/):

```
DRAW
├── Program/
│   ├── main.cpp           # Ponto de entrada do aplicativo
│   ├── CMakeLists.txt     # Mapa: alvos draw_engine, draw_net, draw_ui e o aplicativo DRAW
│   │                      # (cada pasta de src/ lista as próprias fontes no seu CMakeLists.txt)
│   ├── src/
│   │   ├── core/          # Tile 256x256, SparseGrid, Canvas, Histórico transacional, Logger
│   │   ├── brush/         # Estabilizador temporal, Interpolação sub-pixel, Motor de dabs
│   │   ├── render/        # Compositor de camadas, Modos de mesclagem, SIMD (SSE2)
│   │   ├── io/            # Leitura e escrita de .draw, .sai2 e .sai v1; importação de pincéis
│   │   ├── filters/       # Filtros de imagem (desfoque, matiz/saturação, brilho/contraste)
│   │   ├── net/           # Draw Coop: pintura colaborativa em rede local ou VPN
│   │   ├── tools/         # Ferramentas: Balde, Gradiente, Recorte, Seleção, Transformação
│   │   ├── cli/           # Linha de comando (benchmark, replay de traços)
│   │   └── ui/            # Interface gráfica Qt 6, uma pasta por assunto
│   │       ├── main_window/   # Janela principal (StartMain) e menus
│   │       ├── canvas/        # Área de desenho: entrada da caneta, repintura, navegação, seleção
│   │       ├── brush/         # Editor, lista e importação de pincéis
│   │       ├── layers/        # Painel de camadas
│   │       ├── tool_panels/   # Paleta e opções das ferramentas, barra rápida
│   │       ├── color/         # Roda de cores, sliders, paleta e bloco de rascunho
│   │       ├── coop/          # Telas e controle da pintura em rede
│   │       ├── dialogs/       # Janelas avulsas (novo documento, filtros, sobre, referência)
│   │       ├── preferences/   # Janela de preferências, atalhos e editor de tema
│   │       ├── shortcuts/     # Registro e mapa de atalhos de teclado
│   │       ├── workspace/     # Disposição dos painéis, perfis e configurações do usuário
│   │       ├── document/      # Documentos abertos, abas e salvamento automático
│   │       ├── qt_bridge/     # Pontes entre o motor (sem Qt) e o Qt
│   │       ├── common/        # Aparência do aplicativo e ícones
│   │       ├── theme/         # Temas, cores e métricas da interface
│   │       └── forms/         # Formulários do Qt Designer (.ui)
│   ├── tests/             # Todos os testes (CTest); golden/ guarda as imagens de referência
│   ├── resources/         # Fonte embutida, manifesto e ícone do Windows
│   └── scripts/           # Build para Windows, cross-compilation e AppImage
├── docs/                  # Arquitetura, GUI, política de implementação independente
│   └── prints/            # Imagens deste README
├── specs/                 # Especificações de formatos de arquivo e da matemática do traço
├── agents/                # Fichas de comportamento do programa, por área
├── .agentes/              # Regras de engenharia, invariantes, roadmap e registro do que foi feito
├── packaging/             # Ícone e atalho de área de trabalho (Linux)
├── cmake/                 # Toolchain para compilar para Windows a partir do Linux
└── .github/workflows/     # Build e testes automáticos (Linux e Windows)
```

### Onde encontrar cada coisa

| Procuro... | Está em |
|---|---|
| Como o pincel pinta (carimbo, pressão, estabilizador, dedo) | [`Program/src/brush/`](Program/src/brush/) |
| Camadas, ladrilhos, desfazer/refazer | [`Program/src/core/`](Program/src/core/) |
| Modos de mesclagem e composição das camadas | [`Program/src/render/`](Program/src/render/) |
| Abrir e salvar arquivos, importar pincéis | [`Program/src/io/`](Program/src/io/) |
| Uma ferramenta (balde, seleção, transformar) | [`Program/src/tools/`](Program/src/tools/) |
| Pintura em rede | [`Program/src/net/`](Program/src/net/) (protocolo) e [`Program/src/ui/coop/`](Program/src/ui/coop/) (telas) |
| A janela principal e os menus | [`Program/src/ui/main_window/`](Program/src/ui/main_window/) e [`forms/startmain.ui`](Program/src/ui/forms/startmain.ui) |
| Uma janela ou painel desenhado no Qt Designer | [`Program/src/ui/forms/`](Program/src/ui/forms/) (o código de cada um está na pasta do assunto, com o mesmo nome) |
| A área de desenho na tela | [`Program/src/ui/canvas/`](Program/src/ui/canvas/) |
| O editor e a lista de pincéis | [`Program/src/ui/brush/`](Program/src/ui/brush/) |
| O painel de camadas | [`Program/src/ui/layers/`](Program/src/ui/layers/) |
| A roda de cores e a paleta | [`Program/src/ui/color/`](Program/src/ui/color/) |
| Atalhos de teclado e preferências | [`Program/src/ui/shortcuts/`](Program/src/ui/shortcuts/) e [`Program/src/ui/preferences/`](Program/src/ui/preferences/) |
| Cores e temas da interface | [`Program/src/ui/theme/`](Program/src/ui/theme/) |
| Um teste | [`Program/tests/`](Program/tests/) (`test_<assunto>.cpp`; a lista está em [`docs/MODULES_AND_TESTING.md`](docs/MODULES_AND_TESTING.md)) |
| O que falta fazer e o que já foi feito | [`.agentes/ROADMAP.md`](.agentes/ROADMAP.md) e [`.agentes/done.md`](.agentes/done.md) |

- **Canvas em ladrilhos**: a imagem é dividida em ladrilhos de 256 × 256 pixels e só as áreas pintadas ocupam memória.
- **Motor sem Qt**: `core/`, `brush/`, `render/` e `io/` não dependem do Qt, então o motor compila, roda e é testado sem interface.
- **Traço determinístico**: o mesmo traço gravado reproduz os mesmos pixels, o que permite testes por imagem de referência e a pintura em rede.

Mais detalhes em [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

---

## 🛡️ Implementação Independente

O DRAW é um programa próprio, não uma cópia do Paint Tool SAI ([`docs/CLEANROOM_POLICY.md`](docs/CLEANROOM_POLICY.md)):
- **Zero código proprietário ou descompilado**: nenhuma instrução assembly ou código extraído de binários proprietários entra no repositório.
- **Sem o binário como referência**: o comportamento do programa é definido pelas especificações em [`specs/`](specs/) e pelos testes do próprio projeto.
- **Arquivos do SAI**: o DRAW abre e salva `.sai2` e abre `.sai` para o artista não perder o trabalho que já tem; esse suporte segue as descrições de formato em [`specs/`](specs/).

---

## 🛠️ Como Compilar e Executar

### Pré-requisitos
- Compilador C++20 (GCC 12+, Clang 15+ ou MSVC 2022)
- [CMake](https://cmake.org/) (versão 3.20 ou superior)
- [Ninja](https://ninja-build.org/) (recomendado para compilações ultra-rápidas)
- [Qt 6](https://www.qt.io/) (módulos `Widgets`, `Network` e `Svg`)
- [zlib](https://zlib.net/)

### No Linux (Wayland / X11)
```bash
# 1. Clone o repositório
git clone https://github.com/SrShadowy/DRAW.git
cd DRAW

# 2. Configure o build com Ninja
cmake -B build/Desktop_Debug -G Ninja -S .

# 3. Compile
ninja -C build/Desktop_Debug

# 4. Execute
./run.sh
```

*Para rodar em modo headless (verificação automatizada):*
```bash
QT_QPA_PLATFORM=offscreen ./build/Desktop_Debug/DRAW
```

### No Windows (recomendado: script automático)
O script detecta o kit do Qt Creator (Qt + MinGW/MSVC + Ninja + CMake), compila e gera um
pacote **portátil** em `dist\DRAW-Windows-x64.zip` — roda em qualquer Windows x64 sem Qt instalado.
Com o [Inno Setup 7](https://jrsoftware.org/isdl.php) na máquina, gera também o instalador
(`dist\DRAW-Windows-x64-Setup.exe`, receita em `Program/resources/windows/draw_setup.iss`).

```powershell
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1
```

Opções úteis:
```powershell
# Escolher um kit específico
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1 -QtDir "C:\Qt\6.9.1\mingw_64"

# Processadores antigos: x86-64 puro (SSE2), sem SSE3/SSE4/AVX
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1 -ArchTarget baseline

# Versionar o zip e publicar no GitHub com gh
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1 -Version 0.1.0 -Publish

# Descartar cache de build antigo
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1 -Clean
```

#### Alvos de arquitetura (`-ArchTarget`)

| Alvo | Flag | Roda em | Uso |
|---|---|---|---|
| `standard` (padrão) | *(nenhuma)* | CPUs com SSE3 (2005+) | Build padrão; herda o default do compilador |
| `baseline` | `-march=x86-64` | **qualquer x86-64** (2003+) | Compatibilidade máxima / CPUs antigas |
| `sse4` | `-march=x86-64-v2` | SSE4.2 (2008+) | Meio-termo |
| `avx2` | `-march=x86-64-v3` | AVX2 (2013+) | Máxima performance |
| `native` | `-march=native` | só a CPU que compilou | Benchmarks locais; **nunca distribuir** |

Notas importantes:

- **SSE2 não é opcional.** Ele faz parte da ABI x86-64: todo binário 64-bit usa SSE2. O piso real
  é `baseline`; não existe "sem SSE".
- **`standard` não é baseline.** Ele não passa `-march`, então herda o default do compilador — no
  MinGW que acompanha o Qt isso é `nocona` (**SSE3**). Use `-ArchTarget baseline` para garantir
  CPUs de 2003–2005.
- **Custo medido de `baseline` vs `standard`**: 0,56 ms vs 0,55 ms no cenário `small` (ruído) e
  2,3 ms vs 2,2 ms no `large` — cerca de **4%** nos casos que exercitam o compositor. Para
  distribuição ampla, é o trade-off recomendado.
- **As DLLs do Qt não bloqueiam CPUs antigas.** O Qt 6 traz blobs AVX2 compilados com dispatch em
  runtime (24 blocos isolados em `Qt6Gui.dll`); em CPU sem AVX eles nunca são chamados. Verificado:
  zero `ymm` no `DRAW.exe` do alvo `baseline`.
- O script **verifica o binário** depois do build (etapa 6) e falha se encontrar instruções acima
  do alvo pedido — o gate pega objeto antigo em cache ou biblioteca compilada com flag mais alta.

Alternativa MSVC: `Program\scripts\build_windows_msvc.bat` (carrega o ambiente do Visual Studio 2022
automaticamente; requer um kit `msvc2022_64` instalado).

<details>
<summary>Build manual (sem o script)</summary>

```powershell
# MinGW (kit que acompanha o Qt Creator)
cmake -B build\Windows_MinGW_Release -G Ninja -S . ^
      -DCMAKE_BUILD_TYPE=Release ^
      -DCMAKE_PREFIX_PATH="C:\Qt\6.9.1\mingw_64" ^
      -DCMAKE_CXX_COMPILER="C:\Qt\Tools\mingw1310_64\bin\g++.exe" ^
      -DCMAKE_MAKE_PROGRAM="C:\Qt\Tools\Ninja\ninja.exe" ^
      -DDRAW_ARCH_TARGET=baseline
cmake --build build\Windows_MinGW_Release --parallel
```
</details>

### Do Linux para Windows (cross-compilation)

Gera o pacote portátil de Windows **sem sair do Linux**, em `dist/DRAW-Windows-x64-cross.zip`:

```bash
Program/scripts/build_windows_cross.sh            # build + pacote + smoke test no Wine
Program/scripts/build_windows_cross.sh --tests    # também roda o CTest (Debug) no Wine
```

Requer `mingw-w64-gcc`, `mingw-w64-binutils`, `cmake`, `ninja`, `curl` e o `qt6-base` do sistema
(fornece moc/uic/rcc); `wine` é opcional (smoke test e testes). Com o Inno Setup 7 em
`~/.local/share/draw-cross/innosetup`, gera também o instalador.

Na primeira execução o script compila, **uma única vez**, o `qtbase` (mesma versão do Qt do
sistema) e a `zlib` com o próprio MinGW e guarda em `~/.local/share/draw-cross` (cerca de 3 min
com 24 threads). Isso é necessário porque o MinGW das distros Linux usa a **UCRT**, enquanto o
Qt oficial para MinGW é compilado contra a **msvcrt** — misturar as duas C runtimes no mesmo
processo corrompe memória. Os downloads são conferidos por SHA-256.

**Aparência igual em todo sistema**: o programa usa o estilo-base Fusion do Qt, desenha os próprios
ícones e embute a fonte Noto Sans ([`Program/resources`](Program/resources/README.md)), então a
interface não depende do tema, das fontes nem dos ícones instalados no Windows ou no Wine. O
executável de Windows leva um manifesto que põe as APIs de arquivo em UTF-8: pastas e arquivos com
acento abrem normalmente (Windows 10 1903 ou mais novo).


---

## 🧪 Testes

A suíte cobre motor, rede e interface e roda sem abrir janela:

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug
```

Para rodar um só: `ctest --test-dir build/Desktop_Debug -R Nome`.

---

## 🗺️ Roadmap

- O que está por fazer, em ordem e com gate de saída: [`.agentes/ROADMAP.md`](.agentes/ROADMAP.md).
- O que já foi entregue (F0 a F20 e as fases seguintes): [`.agentes/done.md`](.agentes/done.md).

---

## 🙏 Agradecimentos e Inspirações

**Às minhas cobaias**, que usaram o DRAW quando ele ainda quebrava toda hora: Caio Carmo, Vavakin (que também teve a ideia do coop e fundou a Tiny Software, empresa que talvez exista), Ana / Maktolina, SmoLL_iCe, Gabi, Tony / Bolonha e Flam. 🐀 E ao gato do "Work!!", que foi selecionado, esticado e entortado sem nunca reclamar. 🐈

O DRAW só existe porque outros programas mostraram o caminho. Nenhum deles tem vínculo com este projeto, e os nomes pertencem aos seus donos; fica aqui o agradecimento e o registro do que aprendemos com cada um.

| A quem | O que nos inspirou |
|---|---|
| **PaintTool SAI / SAI 2** (SYSTEMAX) | O ponto de partida. Um programa leve, que abre na hora e responde ao traço sem atraso: é essa sensação que o DRAW persegue. Daí vêm a interface compacta, os níveis do estabilizador (1 a 15 e S-1 a S-7) e a decisão de abrir e salvar `.sai2`. O projeto nasceu, aliás, da falta de um SAI para Linux. |
| **Krita** | A maior referência do editor de pincéis: o modo Sketch, a ponta gerada por código (o "auto brush"), a textura de padrão e o spray. O DRAW também importa pincéis do Krita (`.kpp` e `.bundle`). |
| **Harmony** | Os pincéis procedurais de onde vem a ideia do modo Sketch. |
| **Clip Studio Paint** | Ideias de interface: o efeito "Cor da camada", a barra flutuante de seleção e as categorias de ferramentas. |
| **GIMP** | Os formatos abertos de pincel `.gbr` e `.gih`, que o DRAW lê, e uma das referências de algoritmo do dedo (smudge). |
| **MyPaint (libmypaint)** | A outra referência de algoritmo do dedo: como a tinta se desfaz ao ser arrastada para a área transparente. |
| **Adobe Photoshop** | O formato `.abr`, que virou a moeda comum dos pincéis; o DRAW importa as pontas dele. |
| **Qt, zlib, Noto Sans, CMake e Ninja** | A base sobre a qual o programa é construído, empacotado e desenhado na tela. |

As referências de algoritmo foram só de leitura: o código do DRAW é próprio ([`docs/CLEANROOM_POLICY.md`](docs/CLEANROOM_POLICY.md)).

A todos que fazem e mantêm esses programas, e a quem desenha com eles: obrigado.

---

## 📖 Como o DRAW nasceu

Comecei o DRAW lá pelo meio de 2026. Foi uma mistura de vontades: fazer um programa de desenho maneiro, ter algo como o SAI no Linux e testar o meu nível.

No começo ele nem estava no GitHub. Era uma pasta na minha máquina e uma lista enorme de nomes, tudo trocadilho: RIP (*Raster Illustrator Program*), POP (*Paint On Pixel*), DOT (*Draw On Tablet*), PAL (*Painting & Art Layers*), TIP (*Tablet Inking Program*)... Só subi para um repositório, privado, quando a lista já tinha caído para uns três. DRAW (*Digital Raster Art Workspace*) era só o nome piloto. Ficou.

<div align="center">
<img src="docs/prints/historia_gato.png" alt="Versão antiga do DRAW no Windows, com um gato piscando e a palavra Work!! em vermelho" width="760" />
<p><em>O DRAW bem no começo, rodando no Windows. O Vavakin pediu uma build, então fui para a partição do Windows, compilei, fiz uns ajustes e testei com a minha mesa. Work!! Usava 48,7 MB de RAM, e o agrupamento de camadas ainda era um lixo.</em></p>
</div>

<div align="center">
<img src="docs/prints/historia_sumi.png" alt="Rascunho da Sumi numa versão antiga do DRAW, com o esboço claro por baixo do traço" width="760" />
<p><em>Um rascunho da Sumi, a mascote, daquela época, feito no próprio DRAW: o esboço numa camada a 13% e o traço por cima.</em></p>
</div>

Um dos meus bugs favoritos: dava para navegar para fora da folha até o infinito. Só descobri quando mexi no zoom, ele bugou, me jogou longe e eu não achava mais o desenho. Hoje pelo menos 10% da folha fica sempre à vista.

O coop foi ideia do Vavakin. Ele perguntou, só de curiosidade, se seria muito difícil duas pessoas desenharem ao mesmo tempo. Eu disse que dependia: os dois precisariam ter os mesmos pincéis, então pincel personalizado talvez ficasse de fora. A primeira versão saiu no mesmo dia, e o pincel personalizado acabou entrando depois.

O código era sujo e cheio de piada minha nos comentários. Em dezembro limpei tudo e abri este repositório do zero, por isso o histórico parece curto.

Uso bastante IA para programar, e tem função inteira aqui escrita por ela. O que entra e como tem que funcionar, quem decide sou eu. Eu testo desenhando, e meus amigos também, em horas de call. O que ainda falta testar está no [roadmap](.agentes/ROADMAP.md), e se algo quebrar aí, me conta que eu arrumo.

---

## 🤝 Como Contribuir

Contribuições são muito bem-vindas! Por favor, leia nosso [**Guia de Contribuição**](CONTRIBUTING.md) antes de submeter pull requests. Ele contém:
- As 7 regras essenciais do projeto.
- Comandos para validar os gates de auditoria (G1 a G7).
- Padrões de código e convenções de commit.

---

## 📄 Licença

Este projeto é software livre distribuído sob os termos da licença **GNU General Public License v3.0 (GPL-3.0)**. Consulte o arquivo [LICENSE](LICENSE) para mais detalhes.
