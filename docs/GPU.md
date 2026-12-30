# GPU no DRAW — guia de manutenção

> Como a placa de vídeo funciona **hoje**. O histórico datado (medições, decisões e tentativas de
> 2026-12-21/22) foi para [`.agentes/done.md`](../.agentes/done.md), seção “F64 — GPU”.
> Complementa [`.agentes/ROADMAP.md`](../.agentes/ROADMAP.md) (o quando) e
> [`.agentes/AGENTS.md`](../.agentes/AGENTS.md) (o como/invariáveis).

---

## 1. Regras que não mudam

| Regra | Na prática |
|---|---|
| G3 — engine sem Qt | Interface (`brush/dab_accelerator.hpp`, `brush/stroke_route.hpp`) fica no motor; todo OpenGL fica em `ui/`. |
| I6 / G6 — um compositor só | A placa não cria um segundo `Renderer`; a composição do documento passa por `Renderer::CompositeRect`. O sanduíche da camada residente reusa `Renderer::ComposeTileStraight`. |
| I8 — determinismo | GPU é opt-in e comparada por tolerância; `GoldenReplay` e golden de pincel rodam no processador. |
| I9 / ADR-001 | Straight alpha no documento; a textura da camada na placa também é de alfa direto. Pré-multiplicados são os ladrilhos compostos da vista e o resumo de baixo/cima da camada residente; o programa da vista residente pré-multiplica a camada na hora de misturar (`gpu_stroke_shaders.hpp`). |
| Sem número, sem “mais rápido” | Toda alegação de ganho exige antes/depois na mesma máquina. |
| G5 | Nenhum `.cpp`/`.hpp` de `Program/src/` passa de 400 linhas; quando aperta, divide por responsabilidade. |

O contexto é um só (`Gpu::Context`, `ui/gpu/gpu_context.{hpp,cpp}`): `QOpenGLSurface` +
`QOpenGLContext` 3.3 core, `#if QT_CONFIG(opengl)` com ramo `#else` que recusa a placa. Tudo é desenhado
nele. A exceção é a janela (F64b, §5): o `QOpenGLWidget` do canvas tem o contexto do Qt, que só divide as
texturas com o nosso. Não há Vulkan nem `QGraphicsScene`.

---

## 2. Onde cada coisa mora

| Assunto | Arquivos |
|---|---|
| **Contexto e uniformes** | `ui/gpu/gpu_context.{hpp,cpp}` |
| **Política de memória (teto, ociosidade, reserva da vista)** | `ui/gpu/gpu_memory_policy.hpp` |
| **Donos automáticos de textura/FBO** | `ui/gpu/gpu_handles.hpp` (`Gpu::Texture`, `Gpu::Framebuffer`) |
| **Preferências, estado, contadores, HUD** | `ui/gpu/gpu_status.{hpp,cpp}`; HUD em `ui/canvas/canvas_perf_monitor.cpp` |
| **Escolha de placa** | `ui/gpu/gpu_devices.{hpp,cpp}`; página em `ui/preferences/gpu_preferences_page.{hpp,cpp}`; persistência `io/user_settings_gpu_io.*` |
| **Vista pela placa** | `ui/canvas/canvas_gpu_view.{hpp,cpp}`, `canvas_gpu_state.{hpp,cpp}`, `canvas_gpu_resources.{hpp,cpp}`, `gpu_tile_textures.{hpp,cpp}` |
| **Canvas como superfície da placa (F64b)** | `ui/canvas/canvas_gpu_surface.{hpp,cpp}` (as duas filhas), `canvas_surface_painter.cpp` (o que vai em cada uma), `ui/gpu/gpu_surface_target.hpp`; preparo antes do `QApplication` em `ui/gpu/gpu_surface_setup.{hpp,cpp}` |
| **Sessão de camada (comum às ferramentas)** | `ui/gpu/gpu_layer_session.{hpp,cpp}` |
| **Volta dos pixels aos ladrilhos** | `ui/gpu/gpu_tile_readback.{hpp,cpp}` (tudo, esperando); `gpu_tile_landing.{hpp,cpp}` (em blocos, sem esperar); ao soltar, `ui/canvas/canvas_stroke_landing.{hpp,cpp}` |
| **Seleção como máscara na placa** | `ui/gpu/gpu_selection_mask.{hpp,cpp}` |
| **Camada residente (tela durante o traço)** | `ui/gpu/gpu_stroke_view.{hpp,cpp}`, `gpu_stroke_view_state.hpp`, `gpu_stroke_view_paint.cpp`, `gpu_stack_tiles.{hpp,cpp}`, `gpu_composed_tile.{hpp,cpp}`, `gpu_stroke_shaders.hpp`, `gpu_stack_shader.hpp`; `render/layer_sandwich.{hpp,cpp}` |
| **Carimbo (famílias e shaders)** | `ui/gpu/gpu_dab_accelerator.{hpp,cpp}`, `gpu_dab_stamp.cpp` (a absorção e o depósito de um carimbo), `gpu_dab_state.{hpp,cpp}`, `gpu_dab_paint.cpp`, `gpu_dab_tip_mix.cpp`, `gpu_dab_idle.cpp`; shaders abaixo |
| **Trecho comum dos shaders** | `ui/gpu/gpu_dab_shaders.hpp` |
| **Família dedo** | `ui/gpu/gpu_dab_smudge_shader.hpp` (absorção com/sem mistura + depósito simples/com mistura) |
| **Família desfoque** | `ui/gpu/gpu_dab_blur_shader.hpp` |
| **Família pintura** | `ui/gpu/gpu_dab_paint_shader.hpp` (programa Ink e programa Marker) |
| **Mistura dentro da ponta** | `ui/gpu/gpu_dab_tip_mix_shaders.hpp` |
| **Interface do motor** | `brush/dab_accelerator.hpp`, `dab_capabilities.{hpp,cpp}`, `stroke_route.{hpp,cpp}`, `color_math.hpp`, `color_mix.{hpp,cpp}` |

Constantes de pixel compartilhadas entre C++ e GLSL ficam em `brush/color_math.hpp` (sRGB, dither,
quantização, desfoque) e `MixSpace()`/`MixSpaceGlsl()` (faixas do pigmento e matrizes LMS); o GLSL
é gerado com essas constantes, sem número copiado à mão.

---

## 3. Quem pinta o traço (uma decisão só)

A pergunta “quem pinta este traço e por quê?” tem uma resposta única:

```
DecideStrokeRoute(StrokeRouteRequest)   // brush/stroke_route.{hpp,cpp}
  ├─ accelerator->AssessStroke(parâmetros, canvas, camada, máscara, contexto)
  │    ├─ aceito ................................... StrokePainter::Gpu
  │    ├─ falta recurso (missing != 0) ............. Worker, se o chamador aceitar segundo plano
  │    └─ recusa de combinação/limite (reason) ..... Cpu (motor da janela, não o trabalhador)
  └─ sem acelerador ............................... Worker se permitido; senão Cpu
```

Quem usa:

- **Motor**: `BrushEngine::BeginStrokePatches` chama `DecideStrokeRoute` com `worker_allowed = false`;
  só chama `DabAccelerator::BeginStroke` se o veredito for `Gpu`. Em recusa chama
  `StrokeDeclined(missing, reason)`, que grava backend/motivo no `Gpu::Status`.
- **Pincelada em segundo plano**: `CanvasStrokeHandler::WorkerStrokeAllowed` (em
  `canvas_stroke_worker.cpp`) chama a mesma função com `worker_allowed = true`; `TryBeginWorkerStroke`
  grava `pincelada em segundo plano` no HUD.
- **HUD**: `CanvasPerfMonitor` e a página de Preferências leem `Gpu::Settings::CurrentStatus()`;
  o motivo vem de `StrokeDeclined`, de `BeginStroke` (`ativo`/`ativo, camada na placa`) ou do
  trabalhador.

Regras da negociação:

- `StrokeRequirements` (`brush/dab_capabilities.{hpp,cpp}`) lista o que o traço usa: modo, mistura,
  ponta, textura, variação, tinta própria, mistura na ponta, pincel que carrega tinta, tinta molhada,
  cerdas, fita, contorno, sketch, seleção, área do traço (F65), trava de transparência, máscara, simetria e sala. Um
  campo novo em `BrushParams` quebra a compilação em `CheckBrushParamsInventory` até ser classificado.
- `DabAccelerator::Capabilities()` é só o conjunto de recursos **sem combinação**; o padrão de
  `AssessStroke` compara requisitos × capacidades. O acelerador pode sobrescrever `AssessStroke`
  para expressar combinações e limites (é o que `GpuDabAccelerator` faz).
- `GpuDabAccelerator::Capabilities()` declara: `ModeBlur`, `SmudgePlain`, `SmudgeMixPatch`,
  `MixPerceptual`, `MixPigment`, `PaintLoad`, `CarryInk`, `TipMix`, `CustomTip`, `Texture`,
  `DabVariation`, `Selection`, `LockedAlpha`. Modos de pintura (Cor/Pincel/Aquarela/Marcador) **não**
  ficam nessa lista: `AssessStroke` os aceita somente com mistura perceptual ou pigmento (com a
  mistura comum o processador é mais rápido) e recusa o resto como `missing` (`ModeBinaryPen`,
  `ModeEraser`, etc.).
- `GpuDabAccelerator::AssessStroke` também confere o contexto/thread, limite de textura e o teto
  único de memória via `LayerSession::Validate`; o motivo devolvido é o que o HUD mostra.

**Como levar um pincel novo para a placa:** implementar a conta no arquivo da família (ou criar
uma família nova se for outro tipo de ferramenta), acrescentar o requisito em `StrokeRequirements`
se for um campo novo, aceitar a combinação em `AssessStroke` e provar no `GpuDab`/teste próprio.
Sem isso o traço continua no processador (ausência = não suportado).

---

## 4. Carimbo pela placa (dedo, desfoque e pintura)

`GpuDabAccelerator` é o `DabAccelerator` da placa. O motor continua dono de onde cai o carimbo,
ladrilhos tocados, cópias para desfazer e sujeira. A canalização pesada fica em
`Gpu::LayerSession`:

1. `UploadTiles(box)`: envia os ladrilhos da camada que a sessão ainda não tem (ausente =
   transparente) e conta os enviados.
2. `CopyBox(box)`: copia a caixa atual para uma textura auxiliar (destino “antes do carimbo”).
3. `BindLayerTarget()`: a camada vira o alvo do desenho.
4. `MarkAhead(region)`: registra onde a placa está à frente da memória.
5. `Flush()`: traz de volta os trechos riscados por blocos de transferência (`Gpu::TileReadback`, dois PBOs em
   rodízio) e copia em paralelo para os ladrilhos; sem bloco, lê direto para o ladrilho.
6. `BeginResident` / `PaintResidentOver`: a tela acompanha sem esperar o `Flush` (seção 5).
7. `ReleaseIdle` / `Textures`: limpeza pedida pelo próprio carimbo (seção 6).

Os programas são compilados por `GpuDabAccelerator::WarmUp`, chamado ao abrir o DRAW e ao aplicar as
Preferências com a pincelada ligada. Programa novo do carimbo entra em `EnsurePrograms`, ou o primeiro traço
volta a esperar o driver.

### 4.1 Famílias e programas

Não existe um programa de depósito com chaves de modo. A família do carimbo é decidida em C++
(`State::FamilyOf`) e cada uma tem arquivo e programa próprios:

| Família | Programas | Shader |
|---|---|---|
| Dedo simples | absorção `AbsorbPlainFragment`; depósito `SmudgePlainDepositFragment` | `gpu_dab_smudge_shader.hpp` |
| Dedo com mistura / pincel que carrega tinta | absorção `AbsorbMixFragment`; depósito `SmudgeMixDepositFragment` | `gpu_dab_smudge_shader.hpp` |
| Desfoque | depósito `BlurFragment` | `gpu_dab_blur_shader.hpp` |
| Pintura (Cor/Pincel/Aquarela) | depósito `PaintFragment(false)` | `gpu_dab_paint_shader.hpp` |
| Marcador | depósito `PaintFragment(true)` (constante `marker`, sem uniforme de chave) | `gpu_dab_paint_shader.hpp` |

O trecho comum (`DepositCommonGlsl()` em `gpu_dab_shaders.hpp`) traz só o que todas as famílias
usam: destino, seleção, ponta, textura, cobertura, dither e quantização. O espaço de mistura é
concatenado apenas nos programas que o usam (dedo com mistura e pintura); a soma da ponta
(`TipMeanGlsl`) só entra no dedo com mistura. `Stamp()` escolhe o programa da família e configura
apenas os uniformes dela; `AbsorbMixPatch()` escolhe absorção simétrica simples/mistura do mesmo
jeito. Cada `State::Program` guarda `{GLuint id; Gpu::Uniforms uniforms;}`.

### 4.2 Contas e contrato de pixel

- A conta de cada família é a mesma do processador em estrutura; o `GpuDab` compara por
  tolerância própria:
  - dedo / pincel de tinta / pintura: média < 0,05, máxima ≤ 4 níveis (medido 0,001–0,007);
  - Desfoque: média < 0,2, máxima ≤ 8 (medido 0,06–0,09/4–5); na borda de um ladrilho que nunca
    existiu, média < 0,5 e máxima ≤ 8 (teste de borda do Desfoque no `GpuDab`).
- O Desfoque **não é a mesma conta** do processador por construção: o CPU percorre pixels em
  ordem e lê vizinhos já alterados no carimbo; a placa lê todos como estavam antes. O vizinho em
  ladrilho inexistente vale o próprio pixel no CPU e transparente na placa.
- O contrato de alfa: documento straight; na placa a camada vira RGBA8 e o depósito usa o dither
  determinístico do motor (constantes de `color_math.hpp` geradas no GLSL).
- O Pincel/Aquarela leem o pixel sob a ponta via `DabAccelerator::ReadPixel`; o acelerador copia
  o pixel para uma textura 1×1 e lê dela (ler a textura grande tem efeito colateral de driver,
  medido em `done.md`).
- `AbsorbMixPatch` recebe `plain` para o dedo simples; a absorção simples não tem espaço de
  mistura nem puxão de ponta.

### 4.3 Camada residente

`LayerSession::BeginResident` + `GpuStrokeView` mostram a camada riscada direto da placa durante o
traço:

- `GpuStrokeView::WhyNot` exige papel opaco, vista em cores e um `LayerSandwich` válido:
  `ResolveLayerSandwich` recusa camada oculta, com contorno (dela ou de pasta em volta), dentro de pasta isolada, pintura na
  máscara, camada com contorno recortada por ela, pasta que é base de recorte de outra, e mais de `kMaxSandwichSteps` passos
  acima. Modo de mesclagem **abaixo** não atrapalha.
- **Dois programas.** Tudo em Normal (`LayerSandwich::simple`): três partes, `gpu_stroke_shaders.hpp`.
  Com máscara, recorte, cor de camada ou modo de mesclagem na camada ou acima dela:
  `gpu_stack_shader.hpp`, a conta de `BlendMath` por pixel, com uma textura por passo de cima
  (`GpuStackTiles`; normais seguidas viram um passo) e outra com quanto a camada aparece (máscara; a base
  do conjunto de recorte vem na textura `clip_base`). **Modo de mesclagem novo entra também ali**; o `GpuResidentUi` (teste 7) percorre
  todos. Nesse programa o ladrilho é sempre composto antes de filtrar, nas duas vistas.
- As texturas da pilha para a folha inteira têm de caber no teto; senão o traço segue na placa, sem
  ficar residente.
- Tudo que o traço usa na placa é reservado antes do primeiro carimbo (`State::ReserveStroke`): ou o
  traço inteiro vai pela placa, ou o traço inteiro fica no processador. Recurso novo entra ali.
- O contorno da folha faz parte do trecho mostrado: por baixo das camadas com a vista pelo processador
  (no shader), por cima com a vista pela placa, como cada caminho o desenha parado.
- Com a vista também pela placa, cada ladrilho riscado é composto em resolução nativa e reduzido pelos
  níveis da textura (`GpuComposedTile`), como a vista parada; com a vista pelo processador, cada parte
  é filtrada direto (bilinear). Trocar um pelo outro faz as linhas finas mudarem em volta do traço.
- `GpuStrokeView` compõe `papel ⊕ abaixo ⊕ camada ⊕ acima` por ladrilho riscado, direto na superfície
  da janela ou, sem ela, lendo de volta só o trecho; `Renderer::ComposeTileStraight` faz as partes de baixo/cima (G6 = um compositor).
- Enquanto residente, `DabAccelerator::DefersTileWriteback()` é verdadeiro e
  `BrushEngine::TilesDeferred()` responde pela regra. A tela pintada pelo processador não recompõe
  os ladrilhos sujos durante o traço (`CanvasRenderHandler::FlushPendingDirtyTiles`); quem for ler
  ladrilhos no meio do traço chama `BrushEngine::FlushAcceleratedPixels()` antes. O motor também não pergunta à
  memória se um ladrilho já riscado está vazio (`tiles_behind` em `CollectDabTileWorkItems`).
- Os ladrilhos voltam sem ninguém esperar a placa (`Gpu::TileLanding`): durante o traço, os que o pincel deixou
  para trás; ao soltar, o resto, em passos, com o traço ainda aberto no motor (`CanvasStrokeLanding`). Só então
  `EndStroke` fecha. Traço pequeno fecha no próprio soltar, com `Flush()` (`done.md` §3.29).
- Durante o pouso `IsInStroke()` é verdadeiro, mas a caneta já soltou: código que pergunta pela mão usa
  `CanvasStrokeHandler::PenInStroke`; quem vai mexer no documento chama `SettlePendingStroke`.
- Entre traços a textura da camada fica, e `LayerSession` guarda (dividido) o ladrilho que cada pedaço dela
  representa: no traço seguinte só vai de novo o que mudou (`done.md` §3.24).

---

## 5. Vista pela placa

`CanvasGpuView` / `GpuState` desenham fundo, papel e ladrilhos já compostos. `DRAW_GPU_VIEW=1` força a
opção. Há dois destinos:

- **Superfície (F64b), sem leitura de volta, em qualquer zoom.** Existe quando a opção já estava ligada
  ao abrir o programa: `PrepareSurfaceBeforeApplication` lê o `settings.bin` antes do `QApplication`,
  porque contextos divididos só podem ser pedidos ali. O `CanvasWidget` continua um `QWidget` e ganha
  duas filhas transparentes à entrada: embaixo o widget de OpenGL, cuja textura o nosso contexto
  escreve; em cima a `CanvasOverlay`, onde `CanvasRenderHandler::Paint` passa a pintar as sobreposições.
  Papel transparente, preto e branco ou falta de memória: a filha de cima pinta o quadro inteiro pelo
  processador, até a placa voltar.
- **Memória (F64a), com `glReadPixels`.** Opção ligada no meio da sessão, ou contextos sem divisão. Só
  entra com zoom < 100% ou vista girada (`WhyNotGpu`).

Opção desligada: nenhuma filha é criada e o caminho é o de sempre.

- O Qt não chama o `paintGL` da filha quando o pai repinta: quem escreve na textura é a pintura da
  `CanvasOverlay`, antes da composição da janela. Não mover esse desenho para o `paintGL`.
- Quem cria textura no meio do desenho muda a unidade ativa: a textura da camada riscada é ligada
  depois das outras do ladrilho (`gpu_stroke_view_paint.cpp`; pego pelo `GpuSurface`, teste 2).
- Teste que lê a tela com a superfície ligada soma `GpuSurface()->GrabContent()` e a `CanvasOverlay`;
  `grab()` sai preto na plataforma `offscreen`.

- `GpuTileTextures` guarda **uma textura por posição de ladrilho** (não por `QImage::cacheKey`), o
  que evita o vazamento de texturas por repintura; textura sem uso volta para a reserva e é
  solta quando a vista é recusada por memória.
- O alvo de desenho e os ladrilhos têm os níveis reduzidos contados no orçamento.
- Com a folha a 50% ou menos, o ladrilho vai para a placa já reduzido (1/2 do lado; 1/4 a partir de 25%), porque
  ela só leria os níveis pequenos (`tile_reduction.hpp`, `done.md` §3.25). Uma textura menos reduzida serve
  sempre; ao aproximar, o ladrilho à vista vai de novo, maior.
- A vista nunca compartilha o compositor com a placa: ela recebe `TileCache` já composto pelo
  processador.

---

## 6. Memória de vídeo

Os números da política ficam num lugar só, `ui/gpu/gpu_memory_policy.hpp`: o teto único
(`Gpu::MemoryBudget`), a reserva de 3/4, o teto fixo sem extensão, os 5 s de ociosidade e a reserva
de texturas da vista (120 quadros, até 64 texturas, 4/3 pelos níveis reduzidos).

O **teto único** é `Gpu::MemoryBudget(total, free_now, held)`:

- `total`: memória dedicada lida da placa (`GL_NVX_gpu_memory_info`; se não houver,
  `GL_ATI_meminfo`; sem extensão, teto fixo de 1536 MB);
- o teto é o menor entre **3/4 do total** e **o que o DRAW segura + o que está livre agora**,
  com a memória livre relida a cada conferência;
- `held` é `Gpu::Settings::MostTextureBytesHeld()` (o maior total simultâneo já segurado na
  sessão), porque o driver demora a devolver memória de texturas soltas.

`LayerSession::Validate` (chamado por `AssessStroke` e por `Begin`) confere camada + ferramenta +
vista + vista residente contra o mesmo teto; `GpuState::Render` confere vista + carimbo. Quem não
cabe registra o motivo em MB e fica no processador.

Quem guarda memória “para depois”:
- carimbo entre traços: textura da camada, cópia de trecho e máscara de seleção; devolve depois de
  `Gpu::kIdleReleaseMs` (5 s) sem pintar (`gpu_dab_idle.cpp` / `ReleaseIdleMemory`) e quando outra
  frente pede espaço (`Gpu::Context::AddReclaimer` / `ReclaimIdle`);
- `SelectionMask::Prepare` solta a textura antiga quando a seleção deixa de ser por máscara;
- a vista solta o que não está à vista antes de desistir da placa.

Toda textura e todo alvo de desenho têm dono automático (`Gpu::Texture` / `Gpu::Framebuffer`,
`ui/gpu/gpu_handles.hpp`): os `Drop…` que restam só chamam `Reset`, e a textura sai no `Reset` ou
no destrutor (quando o contexto ainda é o mesmo). `GpuTileTextures` usa os mesmos donos.

Contadores em `Gpu::Status`: ladrilhos enviados (vista/carimbo), bytes lidos de volta, memória de
cada frente. `GpuDabAccelerator::ReleaseIdleMemory` é o que o relógio de ociosidade e o reclaimer
chamam.

---

## 7. Escolher a placa

`Gpu::ListDevices()` e `Gpu::ApplyDevicePreference(id)` (`ui/gpu/gpu_devices.cpp`) alimentam
Preferências → Desempenho. A escolha vale ao reiniciar (o contexto é criado uma vez):

- **Linux**: lista `/sys/class/drm/cardN`, nome da base `pci.ids`, marca `boot_vga`; a escolha vira
  `DRI_PRIME=pci-...` (Mesa) e, para NVIDIA proprietária, as variáveis de offload;
- **Windows**: perfis “alto desempenho”/“economia de energia” gravados na chave de preferências
  por aplicativo do DirectX; exige reiniciar;
- **outros**: só automática.

A escolha é gravada no apêndice `DRAWGPU1` do `settings.bin`; vazio = automática. No Windows a
lista e a gravação foram compiladas, mas não executadas; NVIDIA proprietária no Linux não foi
testada.

---

## 8. Testes, sondas e gates

- Suíte completa: `QT_QPA_PLATFORM=offscreen nice -n 19 ctest --test-dir build/Desktop_Debug -j2`
  (74 entradas CTest / 169 testes + `ProbesSmoke`; 74/74 na RX 9070 XT).
- Entradas da placa: `ctest -R '^(Gpu|.*\.Gpu$)'` (15 entradas: `GpuDab`, `GpuResidentUi`,
  `GpuSurface`, `GpuStatus`, `GpuDevices` e as `.Gpu` de tela com `DRAW_GPU_VIEW=1`). Na Radeon 610M:
  `DRI_PRIME=pci-0000_0e_00_0` — 15/15 passando (orçamento de memória de 384 MB).
- Testes principais: `GpuView`, `GpuDab` (famílias de carimbo, tolerâncias, seleção editada,
  borda do Desfoque, teto único, memória ociosa), `GpuResidentUi` (tela durante o traço e
  prioridade sobre a pincelada em segundo plano), `GpuSurface` (a superfície contra o caminho de
  sempre, quedas e voltas, troca de janela), `GpuStatus` (motivos, contadores, orçamento),
  `GpuDevices` (listagem e página), `DabCapabilities` (requisitos e `DecideStrokeRoute`),
  `LayerSandwich`, `PerfMonitor`.
- Sondas de medição (as rodadas longas continuam fora do CTest): `view_bench_probe`,
  `stamp_gpu_probe`, `oil_gpu_bench_probe`, `stroke_window_probe`, `brush_cost_probe`,
  `move_bench_probe`, `move_window_probe`, `gesture_window_probe`, `liquify_bench_probe` e as probes de coop. `ProbesSmoke` (uma entrada do
  CTest, `Program/tests/probes_smoke.cmake`) executa todas num cenário mínimo (`--smoke` ou
  argumentos pequenos) e falha se alguma deixou de abrir ou de aceitar os argumentos.
- `GpuDab` é organizado em funções nomeadas (shaders, pincel fora do acelerador, dedo, mistura na
  ponta, desfoque, pintura, seleção, memória ociosa, teto) com o cenário passado explicitamente;
  não há mais `g_setup`/`g_all_close` globais.
- Gates: G3 vazio (`grep -rln '#include <Q' Program/src/{core,brush,render,io}`); G6 = 1
  (`Renderer::CompositeRect`); G5 nenhum arquivo de `Program/src/` > 400 linhas; G7 literais
  fracionários não crescer (`color_math.hpp` centraliza os constantes); `GoldenReplay` só CPU.

---

## 9. Limites e dívidas atuais

- **Duas contas (C++ e GLSL)**: constantes são fonte única (`color_math.hpp`/`MixSpaceGlsl`), mas
  a forma das fórmulas ainda existe nos dois lados e é segurada pelos testes por tolerância. Vale
  também para os modos de mesclagem da camada residente (`gpu_stack_shader.hpp`).
- **Desfoque** pela placa não é a mesma conta do processador (ordem dos pixels e vizinho em
  ladrilho inexistente); diferença documentada no `GpuDab`.
- **Driver**: `ReadPixel` usa cópia 1×1 para evitar efeito colateral de leitura da textura grande;
  a causa não foi investigada além da medição.
- **Sincronização por revisão** (D7): `UploadTiles` ainda guarda só o conjunto de ladrilhos já
  enviados no traço; se a CPU escrever no ladrilho durante o traço (coop/simetria), a textura pode
  ficar velha. Simetria e sala são recusadas em `AssessStroke`.
- **Nome legado do formato**: `Front::Stamp`, `gpu_stamp` e `DRAW_GPU_STAMP` continuam com esse
  nome para não quebrar `settings.bin` nem os comandos já documentados; a interface fala
  “pincelada” e todo o código da placa mora em `ui/gpu/`.
- **Superfície (F64b)**: ligar a opção só vale por inteiro ao reiniciar. Soltar o traço em 100% custa
  ~2 ms a mais que sem ela: os ladrilhos riscados são reenviados à placa (`done.md` §3.21).
- **Plataforma**: Windows + NVIDIA visto só por logs de usuários (RTX 2060 SUPER e RTX 5060, `done.md` §3.22, §3.23 e §3.29); placa integrada só pela suíte automática em 610M;
  NVIDIA proprietária no Linux pendente. `settings.bin`/coop não mudam por causa da
  GPU.
- **Fila da placa**: o traço deixa no máximo dois blocos de ~16 Mpx por fazer (`gpu_work_queue`,
  `done.md` §3.26). Reinício do driver no meio do traço (contexto perdido) ainda não é tratado.
- **Falha de memória** é conferida no começo da operação (e no `AssessStroke`), não a cada ladrilho
  da vista residente.

---

## 10. Referências

- [`.agentes/done.md` — F64 — GPU](../.agentes/done.md) — histórico, medições e decisões datadas.
- [`.agentes/ROADMAP.md`](../.agentes/ROADMAP.md) — F64 e ordem de progressão.
- [`.agentes/AGENTS.md`](../.agentes/AGENTS.md) — invariantes, gates e formato de relatório.
- [`.agentes/adr/001-layout-alfa-straight-premultiplied.md`](../.agentes/adr/001-layout-alfa-straight-premultiplied.md)
- [`.agentes/adr/002-tinta-molhada.md`](../.agentes/adr/002-tinta-molhada.md)
- [`docs/ARCHITECTURE.md`](ARCHITECTURE.md)
