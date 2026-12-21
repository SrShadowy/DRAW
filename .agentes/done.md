# Marcos do DRAW (fases concluídas)

> O que já foi entregue, com as decisões, medições finais e limites que ainda importam para quem
> mantém o código. O que falta fazer está no [`ROADMAP.md`](ROADMAP.md).
>
> Este é um resumo: diários, logs e medições intermediárias ficaram no repositório antigo (privado)
> e no `git log`. Caminhos como `ui/<arquivo>` ou `core/<arquivo>` são os da época; hoje as pastas
> são divididas por assunto (`ui/<assunto>/`, `core/<assunto>/`).

**Ordem do arquivo:** fundações (F0–F7) · Linework e seleção (F8) · interface (F9–F16, F37) ·
dedo (F13, com a auditoria de goldens E4) · Draw Coop (F14, F35) · pincéis (F17–F21, F26, F34) ·
desempenho e testes até a F20 · frentes por número (F22 a F63) · "Desempenho e testes (dezembro de
2026)", que termina com a lista **"Tentado e recusado"**.

---

## Fundações

A ordem seguiu as dependências: arquivo confiável antes de refatorar, transação antes do compositor,
replay e medição antes de otimizar. Regra de projeto: não se otimiza o que não se pode provar igual.

### F0 — Confiabilidade de arquivo
- Gravação atômica (`AtomicFileWriter`: `.tmp`, `fsync`, `.bak`, `rename`), autosave periódico (180 s),
  diário de sessão com recuperação e máscaras serializadas no `.draw`.
- Ao salvar em `.sai2`, `CheckCompatibility` avisa o que o formato não representa.

### F1 — Identidade e transação
- Histórico guarda `LayerId` (nunca índice); `Canvas` mantém `id_to_index_` O(1).
- `DocumentTransaction` (RAII, captura de ladrilho por cópia no primeiro toque, rollback, aninhamento
  por junção). Toda mutação de documento passa por ela.
- Orçamento de histórico em bytes (512 MB por padrão).
- Seleção ficou fora do desfazer na F1; desde 2026-12-12 participa (ver "Seleção no histórico").

### F2 — Determinismo e replay
- O estabilizador usa só o `timestamp` do evento, nunca o relógio.
- Formato de traço `DRAWSTRK`, `--record`, `--replay`, `--repeat` e golden images dos 8 modos.

### F3 — Compositor com cache
- Um único compositor (`Renderer::CompositeRect`), ladrilhos resolvidos antes do laço de pixel.
- `ViewState` (pan, zoom, giro, espelho) separado de `Canvas`.
- `TileProjectionCache` LRU, invalidação por ladrilho, sinais granulares na UI (clicar numa camada não
  recompõe) e miniaturas assíncronas.
- Mudar opacidade (8000², 12 camadas, viewport 1280×720): p50 139 → 0,95 ms.

### F4 (F4a e F4b) — Observabilidade
- Contadores de dab, composição e pintura; HUD de diagnóstico (F9/F3, desligada por padrão);
  `--bench`, `--profile` e `scripts/compare_bench.py`.

### F5 (F5a e F5b) — Memória e layout de cor
- **F5a**: ladrilhos transparentes voltam ao sistema (borracha, desfazer, recorte); canvas vazio não
  gasta memória de pixel; uso de RAM visível na barra de status.
- **F5b**: decidida em [ADR-001](adr/001-layout-alfa-straight-premultiplied.md). Alfa *straight* no
  armazenamento; pré-multiplicado só na fronteira. 16 bits por canal fica para fase própria.

### F6 — Fronteiras engine/UI
- Motor sem Qt (`draw_engine`, G3 = 0), `BlendMath` em `core/`, codecs e JSON em C++ puro.
- O JSON de presets não depende de locale (havia bug com vírgula decimal em `pt_BR`).

### F7 — Higiene de repositório
- `.gitattributes` (LF), artefatos fora do índice, `src/` antigo e submódulo órfão removidos.
- `-march=native` fica atrás de `DRAW_ENABLE_NATIVE_ARCH` (desligado). Alvo `baseline` = SSE2 puro,
  conferido no pacote Windows para rodar em CPU antiga.

## Linework e seleção

### F8 (F8a–F8d) — Camadas vetoriais (Linework)
- **F8a**: modelo puro C++ (nós, traços com id monotônico), spline Catmull-Rom e rasterização para
  ladrilhos (união de cápsulas; só a área suja é refeita).
- **F8b**: histórico guarda **traços, não pixels**; desfazer rasteriza de novo.
- **F8c**: ferramentas `Pen`, `Curve`, `Line`, `Edit`, `Pressure`, `Weight`, `Color`, `Eraser`.
  Camada Linework **bloqueia** pintura raster (o grid é derivado do modelo e seria apagado).
  `ToolId` e `ToolCategory` são persistidos: itens novos só no fim.
- **F8d**: no `.draw`, apêndice versionado `DRAW_LINEWORK_1` depois das camadas (build antigo abre
  achatado). `layer_type=1` sozinho **não** promove a camada: só o apêndice autoriza, senão arquivos
  antigos perderiam pixels.
- Armadilhas: `Canvas::Crop` desloca os nós (não o grid) em camada Linework; o dirty cirúrgico mexe só
  nos segmentos vizinhos do nó; `DrawIO::Save` não rasteriza de novo, então grid e modelo precisam
  andar juntos. `CropTool::ExecuteCrop` não registra histórico e hoje não é usado: não ligue sem isso.
- O autosave passou a gravar em worker, sobre um snapshot (UI bloqueada: 188 → 1,6 ms).
  `OnCleanShutdown` espera o pool para um worker atrasado não recriar arquivo.
- Não feito: seleção de nós, corte por interseção, mover/transformar a camada, chunks vetoriais do
  `.sai2` (sem especificação; hoje há aviso e achatamento).

### Seleção — somar e subtrair
Shift soma, Ctrl subtrai (Alt é do conta-gotas), com contorno tracejado e selo `+`/`−` no cursor.

### Seleção no histórico (2026-12-12)
Selecionar, inverter, selecionar tudo e desmarcar são passos próprios (`HistoryType::SelectionChange`).
Mover, transformar, recortar e redimensionar anexam a seleção antes/depois ao mesmo item: undo devolve
pixels/dimensões e seleção juntos. O snapshot compartilha os ladrilhos da máscara (cópia na escrita) e
`Bytes()` conta as máscaras no orçamento de 512 MB. A seleção continua per-user: não é replicada no coop.

### Borda da seleção — Expandir/Encolher (2026-12-12)
`Selection::Morph(delta, round_corner, w, h)` (core/selection_morph.cpp) cresce ou encolhe a borda em
até `kMaxSelectionMorphPx = 64` px. Retângulo com canto reto ajusta a caixa; com canto redondo vira
máscara de retângulo arredondado. Laço/varinha passam por morfologia separável (quadrado) ou em disco
(arredondado), reaproveitando a ideia do `MorphFillMask` do balde; encolher conta a borda do canvas
como fora da seleção. Na UI, os botões em Propriedades [Seleção] abrem `SelectionMorphDialog`
(pixels + "Arredondar Canto."); `CanvasSelectionHandler::MorphSelection` registra um passo
`SelectionChange`. Testes: `WandCropUndo` (formas, borda do canvas e undo/redo).

### Caneta e Borracha de Seleção (2026-12-13; era a pendência SelPen/SelErs da F8)
`ToolId::SelectPen`/`SelectEraser` (no fim do enum: o valor é persistido). `core/selection_stroke.*`
transforma o caminho em máscara de borda dura, por ladrilho e limitada ao canvas;
`tools/selection_tool.*` reaproveita o fluxo do laço (um passo de histórico por traço,
`Selection::Combine` ao soltar); prévia em `ui/canvas/canvas_selection_preview.*`. O tamanho vem do
slider do painel, guardado por ferramenta. Testes `SelectionStroke` e `SelectionBrushUi`.
Limites: borda dura (a seleção não tem meio-termo); sem pressão nem estabilizador (o seletor
aparece no painel, mas não age); a seleção só se atualiza ao soltar.

## Interface e organização

### F9 (F9a, F9b, F9c) — Preferências e perfis de layout
- **F9a**: `UserSettingsStore` (`settings.bin`) e diálogo Preferências (Ctrl+,).
- **F9b**: perfis nomeados (`workspaces.bin`) com visibilidade por componente. O perfil **Default** vem
  de constantes, nunca de arquivo, e não pode ser renomeado nem excluído. Reaproveita
  `saveState()`/`restoreState()`; não há segundo serializador.
- **F9c**: o TAB restaura a visibilidade do perfil ativo; o canvas flutuante entra no perfil.
- **Atenção**: `settings.bin` tolera bytes extras no fim, mas **recusa o arquivo inteiro** se a versão
  mudar. Por isso opções novas entram como apêndices com magic próprio (`DRAWKEY1`, `DRAWBKT1`,
  `DRAWWND1`, `DRAWPLT1`, `DRAWSHP1`), sem subir a versão. Corrompido = só aquele bloco volta ao padrão.

### F10 — Modo imersivo (TAB)
- TAB esconde a HUD e o 2º TAB restaura. É temporário, não grava perfil, não recompõe, e é reservado
  (fora dos atalhos editáveis).
- Correção posterior: gravar layout durante o modo imersivo salvava "tudo escondido". Use
  `IsShownOutsideImmersive`/`DockStateOutsideImmersive`; o carregamento troca máscara vazia por tudo visível.

### F11 — Canvas flutuante
- O mesmo `CanvasWidget` muda de pai (`Ctrl+Shift+F`, botão ou arrastar a aba).
- `LayoutSnapshot` é contrato público: campo novo só **no fim**, com versão nova e leitura da antiga.
- Com o canvas solto, atalhos e drop dependem da janela dona (`FloatingCanvasHost::OwnerOf`).

### F11b — Destacar por aba
- Continua **um** `CanvasWidget`, que migra para a janela do documento ativo; as outras mostram um
  retrato estático. A aba destacada fica oculta na `QTabBar`, então índice de documento = índice de aba.
- Ao fechar uma janela destacada, tire o canvas dela **antes** do `deleteLater`.
- Limite: edição remota do Coop só aparece numa janela sem foco quando ela ganha foco.

### F12 — Atalhos personalizados
- Até 3 combinações por ação; conflito é recusado com o nome da ação ocupante. Cada ação tem id textual
  estável (é ele que vai para o disco). TAB e Espaço são reservados.
- `QKeySequenceEdit` emite sequência vazia no início da captura: não trate como "limpar".
- Seguem fixos, fora do registry: atalhos Ctrl do canvas com foco, `[`/`]`, Del, F9/F3, Enter/Esc.

### F15 — Roda do mouse não altera o pincel
- Slider sem foco ignora a roda (`SliderWheelGuard`): rolar o painel zerava a densidade em silêncio.
- `density = 0` gravada é ignorada ao carregar.

### F16 — Editor de tema
- Campos gerados do próprio JSON do tema, validados por `ThemeStorage::Parse`; prévia ao vivo,
  Cancelar reverte.
- Limite: parte dos painéis só reflete o tema depois de reiniciar.

### Seleção de ferramenta por categoria (2026-12-12)
- Atalhos como B/P/E e os botões da faixa voltam ao **último item usado na categoria** (pincel ou
  preset) em vez da ferramenta genérica; `E` continua alternando borracha ↔ o item exato anterior.
- A memória vive só na sessão (`ui/tool_panels/tool_panel_selection_memory.cpp`); restauração de
  layout/camada é exata e não passa por ela. O botão da faixa emite a ferramenta antes do filtro de
  categoria para o `SetCategoryFilter` não resetar a escolha.
- Teste: `test_tool_selection_memory`.

### Dicas de tecla da faixa de ferramentas (F12, 2026-12-20)
As teclas eram texto fixo em `kStripFixedTools` e mentiam depois de um remapeio. `FixedToolTooltip`
lê as sequências ativas do `ShortcutRegistry` e `StartMain::ApplyUserSettings` reatualiza as dicas.
Espaço (pan) segue descrito entre parênteses: é modificadora reservada. Teste `ShortcutsUi` [8].

### F37 — Aviso de atualização pelas releases do GitHub (2026-12-11)
- Preferência "Verificar atualizações ao abrir" (Preferências → Geral, padrão ligada), no apêndice
  `DRAWUPD1` do `settings.bin`; botão **"Verificar agora"** na mesma página.
- `UpdateChecker`: GET assíncrono a `api.github.com/.../releases/latest` 1,2 s depois de a janela
  abrir, timeout de 10 s. Com 403 (limite anônimo de 60 req/h por IP), lê o `Location` do 302 de
  `github.com/.../releases/latest` e extrai a tag. Comparação numérica por ponto, sem o prefixo `v`
  nem sufixos. Só avisa se a release for maior, em aviso não modal com "Baixar" (abre a página) e
  "Depois". Nada é baixado nem executado.
- Versão local numa fonte só: `DRAW_APP_VERSION`, gerada de `project(DRAW VERSION ...)`.
- Funções puras testadas em `UpdateCheck`, sem rede. Smoke real: API em 403 caiu no fallback.
- Limites: sem cache/ETag nem limite diário (cada consulta gasta uma requisição, o fallback outra);
  sem fallback para a lista de `tags` quando não há release; não repete a checagem na sessão.

### Painel de histórico (2026-12-17)
`ui/document/history_panel_widget.*` (comportamento em `agents/07_gui_ergonomics_architect.md`). Lê
as pilhas do `HistoryManager` (`UndoItems`/`RedoItems`, só leitura) ou, numa sala, os passos do
participante (`CoopSession::OwnHistory`; `CoopUndoUnits` guarda nome e camada). Ir a um passo aplica
todos de uma vez e recompõe uma vez (`CanvasWidget::GoToHistoryStep`). O passo do traço leva o nome
da ferramenta. Teste `HistoryPanelUi` (janela real e sala entre duas janelas). Limites: na sala os
passos são pedidos um a um ao anfitrião; reabrir o painel pelo menu o põe em aba com Camadas, se
estiver na mesma coluna; sem miniaturas.

## F13 — Smudge / Dedo

O dedo antigo fazia média simétrica e não arrastava tinta. Contrato em
`agents/15_smudge_finger_spec.md`.

- **E1**: teste de direção falhando primeiro (`SmudgeDirection`).
- **E2/E3**: modelo de **patch acumulador** (`persistence` uma vez por carimbo, alfa incluído).
  Passos maiores que 2 px são divididos, senão pincel grande deixa faixas.
- **E4 — auditoria de goldens**: 5 goldens divergiam por causa de um dither sem viés, que substituiu o
  truncamento (deixa mais alfa, nunca menos), e pela troca do dedo. Foram regenerados com aprovação.
  - O teste comparava o motor consigo mesmo: a pasta era relativa e ele **gerava** as referências que
    faltavam. Hoje usa `DRAW_TEST_GOLDEN_DIR` e falha se faltar referência.
  - **Regra: golden de pincel só se regenera com causa e medição registradas.**
- **E5**: gates e fechamento.

## Draw Coop (F14 e F35)

Proposta em [RFC 001](rfc/001-draw-coop-lan-mesh.md); contrato de fio em
`agents/16_coop_protocol_spec.md`.

### F14 — Pintura colaborativa em LAN / VPN mesh

**Decisão central:** host autoritativo e modelo híbrido. **A entrada vai ao Host, o estado vem do Host**
(tiles finais comprimidos), porque entre plataformas e compiladores o último bit da matemática difere e
o dedo acumula isso. O motor compila com `-ffp-contract=off` (`/fp:precise` no MSVC) para reduzir a
divergência.

- **C0**: medidor `coop_determinism_probe` (Linux × Windows), ficha do protocolo e `DrawIO` em memória.
  Ladrilho danificado agora é contado e avisado ao abrir, não descartado em silêncio.
- **C1**: `src/net/` (única parte com Qt Network), senha por desafio SHA-256, snapshot, cursores ao vivo.
- **C2**: traços e camadas novas, `BrushEngine` com camada alvo explícita, três modos de sala e dono por
  camada.
- **C2b**: ponta customizada (com cache) e prévia ao vivo do traço dos outros.
- **C3** (**C3a** + **C3b**): pastas e estrutura difundidas como **estado**, não como replay;
  Linework também (o modelo vetorial do Host é a verdade; o Host aloca os ids).
- **C4**: balde, gradiente, transformar e filtros por delta com versão base por tile (compare-and-swap);
  desfazer/refazer do próprio último commit; espectador; checksum e ressincronização por camada.
  Recortar canvas, colar, cortar e mover seguem bloqueados em sala.
- **P0** (ciclo de vida): presença durante a entrada, fechamento que drena a fila, snapshot fora da
  thread da UI. **P1** (latência): `TCP_NODELAY`, lotes de pontos, um só `EncodeFrame` por broadcast.
  **P2** (robustez): versão do app conferida, `Ping` pré-autenticação recusado, rede virtual no fim da
  lista de IPs, limite de cursor no Host.

Armadilhas que continuam valendo:
- Nada modal dentro de sinal da sessão (o loop aninhado destrói o socket).
- Commit atrasado não pode apagar a prévia em andamento (rebase); tiques do catch-up do estabilizador
  também vão à sala, em ordem.
- Todo `.draw` ou quadro recebido é entrada não confiável.
- Testes com `assert()` em Release não testam nada: o CMake compila os testes com `-UNDEBUG`.

Validado em sessão real com Windows e VPN (latências não registradas). Sondas: `coop_session_probe`.

### F35 (F35a–F35e) — Retomar depois de queda
- **F35a**: cada lado confirma a **contagem de quadros confiáveis** recebidos (`Ack`, a cada 50 ms), e
  não o último `seq`: assim a volta continua do quadro exato, até no meio de um traço.
- **F35b/c**: filas com teto; uma por participante no Host. Estourou: documento inteiro.
- **F35d**: token no `Welcome`, 60 s para voltar com o mesmo `peer_id`; pedido repetido é ignorado.
- **F35e**: fora do ar a pessoa **continua pintando**, e as ações vão para a fila.
- Limites: fechar o programa ou o anfitrião cair encerra; não testado em rede real nem no Wine.

### Sala: desfazer, peso do commit e pistas de envio (2026-12-17)

Regras de fio em `agents/16_coop_protocol_spec.md`. O que segue aberto está no ROADMAP.

- **Desfazer por participante.** O anfitrião guardava os últimos 64 commits da sala inteira; agora
  são 64 **por participante** (`kMaxUndoRecordsPerAuthor`), com teto de 1024 ladrilhos (256 MiB).
  Edição de Linework de convidado fica fora da fila de desfazer dele. Teste `CoopUndoQuota`.
- **Commit de traço só com a diferença (protocolo 9).** XOR + zlib 1 contra o retrato de antes,
  decidido por ladrilho (`CoopAuthority::SharedPrevious`); o convidado aplica sobre a base oficial
  e confere o CRC. Teste `CoopCommitDiff`.
- **Fila limpa (protocolo 10).** O autor recebe só uma confirmação com CRC; ladrilho ultrapassado
  sai da fila; desfazer e refazer vão como diferença; quem não fecha o CRC pede só os ladrilhos
  dele (`net/coop_host_commit.cpp`). Corrigido no caminho: a conferência periódica comparava
  camada com edição ainda a caminho e pedia a camada inteira. Teste `CoopQueue`.
- **Duas pistas de envio (protocolo 9).** Cursor, ping/pong e prévia passam à frente; quadro
  grande viaja em pedaços de 16 KiB (`FRAGMENT`); buffer de envio limitado. Corrigido no caminho:
  o `Ctrl+Z` só é oferecido com o gesto inteiro confirmado (`CoopUndoUnits::LastComplete`). Teste
  `CoopConnectionLanes`.

| Medição (2026-12-17, Debug) | Antes | Depois |
|---|---|---|
| Caneta 12 px sobre pintura, bytes por participante (`coop_commit_size_probe`) | 1 219 088 B | 48 762 B (compactar: 6,53 → 0,99 ms) |
| Pincel 180 px sobre pintura | 3 071 958 B | 930 734 B (15,66 → 5,16 ms) |
| Caneta em camada vazia (28,0 KB) e imagem colada na folha (13 193 KB) | | iguais: vão inteiros |
| 8 traços do convidado (`coop_queue_probe`, 1000 kbit/s, 30 ms por sentido) | 1 208 430 B / 13,3 s | 1 272 B / 0,2 s |
| Convidado cola a folha | 2 250 290 B / 36,2 s | 399 B / 12,0 s (o que sobra é a subida) |
| 1 desfazer / 7 desfazeres seguidos | 524 850 B / 6,0 s · 4 353 633 B / 46,6 s | 23 632 B / 0,3 s · 170 600 B / 2,1 s |
| Folha refeita 6 vezes, ladrilhos no fio | 6 742 622 B | 1 407 605 B |
| Atraso do cursor durante envio de 3 371 412 B (`coop_slow_link_probe`), mediana / pior | 18 166 / 36 083 ms | 1 496 / 2 064 ms |

A edição em si leva o mesmo tempo (36,2 → 36,6 s); ligação direta com 48 ladrilhos, 128 → 130 ms;
maior ping mostrado 36 155 → 1 790 ms; 8 traços do anfitrião iguais a antes (214 KB).
Só a prioridade, sem os pedaços: mediana 3 212 ms, pior 5 138 ms. Limite: o buffer limitado reduz
a vazão em conexão de ida e volta longa (perto de 1 a 2 MB/s com 60 ms), também para o documento
de quem entra; o fio das sondas é simulado, não o relay de verdade.

## Pincéis

### Importar pincéis
- `.abr` (Photoshop, só pontas amostradas), `.gbr`/`.gih`, `.kpp` e `.bundle` (Krita), em leitores C++
  puros e defensivos, escritos a partir das specs [05](../specs/05_ABR_BRUSH_FORMAT.md) e
  [06](../specs/06_KRITA_GIMP_BRUSH_FORMATS.md), sem copiar código.
- Limites: do Krita vêm ponta, tamanho, espaçamento e parte das dinâmicas, não o motor dele. `.abr` de
  16 bits não foi conferido com arquivo real.

### F17 — Variação de carimbo
Espalhamento, spray, jitter de tamanho/opacidade/rotação e ponta animada. Sorteio SplitMix64 semeado
pelo traço (I8); cada carimbo consome sempre o mesmo número de sorteios. Dedo nunca varia.

### F18 — Modo Sketch
A ponta não é carimbada: linhas finas ligam pontos do traço próximos entre si.

### F19 — Textura e airbrush
Textura presa ao canvas; airbrush carimba pelo `timestamp` do evento, nunca pelo relógio.

### F20 — Paridade Windows/Wine, build e Smudge paralelo
- Estilo-base Fusion, ícones desenhados pelo programa, Noto Sans embutida, manifesto UTF-8 (sem ele,
  caminho com acento não abre).
- Goldens comparam **pixels**, não bytes do PNG (o zlib muda por plataforma).
- OpenMP com muitas threads piorou o dedo e travava a saída no Wine: paralelo só a partir de um tamanho
  mínimo e com teto de threads.
- `draw_ui` virou biblioteca, e o build caiu de 2032 para 492 passos.

### F21 — Mistura perceptual/pigmento e "Óleo Real"
- Mistura Regular, Perceptual ou Pigmento no dedo, Caneta/Aerógrafo, Pincel, Aquarela e Marcador.
- Desempenho com resultado bit a bit igual: cache de codificação no patch e **uma** região paralela por
  carimbo (`StampMixBatch`), em faixas. Uma região por ladrilho fazia 12 threads perderem para 6; hoje o
  teto é 12, e trabalho pequeno usa 6 (`smudge_mix.cpp`).
- Memória do dedo gigante: patch liberado ao fim do traço e limitado a 2048 células por lado (acima
  disso há pequena diferença visual). Pico do Óleo 5000 px: 1,4 GB → 151 MB.
- `smudge_tip_mix` mistura a cor dentro da largura da ponta; preset "Borrão de Óleo".

**F20, Dedo e Desfoque sobre área vazia (2026-12-15):** alocavam ladrilhos e faziam o carimbo
inteiro sem mudar pixel. `StampCannotChangeEmptyTile` (`brush/brush_ink_dynamics.cpp`): o desfoque
pula o ladrilho vazio com os quatro vizinhos vazios; o dedo pula quando o patch não carrega tinta
(`SmudgeAccumulator::HasInk`). Teste `EmptyAreaStamp`: hashes do motor de antes iguais; o traço só
no vazio deixava 8 ladrilhos alocados e agora deixa os 4 do conteúdo.

### F21a — Catálogo de parâmetros
`brush/brush_param_catalog`: uma declaração por parâmetro (id estável, grupo, faixa, padrão, modos,
formatos). JSON, estado da ferramenta e editor leem dali; o coop continua binário, coberto por teste.
Parâmetro novo no valor padrão = traço idêntico.

### F21b, F21c, F21d — Editor de pincel
Janela com parâmetros gerados do catálogo, busca e restaurar; área de teste com o `BrushEngine`
real; ponta e textura desenháveis (com emenda sem costura). **F21b**: pressão e inclinação
simuladas por sliders para quem usa mouse. **F21c**: duplicar, comparar com o salvo, escolher **por
pincel** quais controles aparecem no painel (`tool_panel_hidden`) e exportar/importar um pincel num
arquivo (`.drawbrush`: mágico + versão, `META` em JSON, `TIP`/`FRAM`/`TEXT` em zlib, gravação
atômica; leitor em `io/brush_file`, sem Qt). **F21d**: ponta ou textura a partir da seleção. Testes
`BrushEditor` [11]–[14] e `BrushEditorEngine/BrushFile`.

### F21f — Pincel que carrega tinta
A ponta guarda um patch de tinta (o do dedo) e pinta com ele: pega a cor sob a ponta, gasta a carga
e recarrega com a cor ativa (`carry_ink`, `ink_charge`, `persistence`). Vale para
Color/Pincel/Aquarela; desligado, o caminho de antes fica byte a byte. Preset "Pincel de Tinta".
Coop: `StrokeBegin` v4.
- Custo (`--bench carry_ink`, 40 eventos, mediana de 4, ms/dab, desligado → ligado): 64 px
  0,038 → 0,067; 200 px 0,252 → 0,219; 600 px 1,069 → 1,083. Por evento, a 64 px: 0,105 →
  0,19–0,205 ms; a otimização de 2026-12-11 **não melhorou** isso (o tempo está no laço por pixel
  da mistura e na atualização do patch).
- Limite: `persistence` não aparece no painel do modo Color (visibilidade do catálogo é por modo).

### F21g — Cerdas
Cada passo vira `bristle_count` (0–32) sub-carimbos em espiral de Vogel, com `bristle_spread`
(abre com a pressão), `bristle_width` e `bristle_tilt`. Cada cerda mantém cor e carga no traço e
amostra a tela no próprio ponto **antes** de qualquer escrita do passo. Vale para
Color/Pincel/Aquarela/Marker/Borracha/BinaryPen. Contagem 0 = traço de antes, bit a bit. Preset
"Cerdas". Coop: `StrokeBegin` v5. G7: brush 441 → 469 (preset e constantes nomeadas de cerda).
- **Lote ordenado (2026-12-11):** as 12 cerdas rodavam quase em série (cada uma toca 1–4
  ladrilhos; a região paralela pede 4+). `StampOne` virou `PrepareDab` + carimbo, e as cerdas
  pintam numa região só (`BrushTileStamper::StampOrderedBatch`): a unidade é o ladrilho e, dentro
  dele, as cerdas seguem a ordem. Bit a bit: `Bristles` [8], 9 hashes do caminho antigo.
- Medição (`--bench bristles`, Debug, 12 cerdas, ms por evento, antes → depois do lote; mediana de
  8, antes = mediana de 4): 64 px 0,110 → 0,100; 200 px 0,605 → 0,525; 600 px 4,415 → 2,605 (o
  carimbo único: 2,745). Na entrega da F21g, sem → com cerdas: 64 px 0,113 → 0,118; 200 px
  0,819 → 0,705; 600 px 2,976 → 4,610.
- Limites: em modo molhado a cerda usa a dinâmica de uma cor só (não há patch por cerda); a carga
  varia a opacidade, não a cor; a variação da F17 não é multiplicada por cerda; Fita/Sketch têm
  precedência sobre as cerdas.

### F21h — Tinta molhada entre traços (2026-12-11)
Desenho no [ADR 002](adr/002-tinta-molhada.md). A tinta continua molhada nos traços seguintes e
seca por contagem de traços ou pela ação "Secar". Decisão do usuário: **molhada entre traços, sem
escorrer**.

- **Plano de umidade** por camada (`Layer::WetGrid`): `a` = quantidade, `rgb` = `dry_at` em 24 bits
  (`core/wet_paint.hpp`). Relógio `Canvas::WetClock`, +1 por traço, nunca recua; nos últimos 4
  traços a umidade cai linearmente.
- **Pincel**: `wet_paint`, `wet_strokes` (1–64, padrão 8) e `dry_pickup` (0–1, padrão 1), nos modos
  que pegam tinta (`brush/brush_wet_paint.cpp`). Desligado = traço de antes.
- **Desfazer**: a transação captura o plano; `HistoryItem` leva `old/new_wet_tiles` (em `Bytes()`).
- **Arquivo**: apêndice `DRAW_WET_1` depois do de Linework, só quando há tinta molhada. O leitor
  antigo (compilado à parte) abriu os arquivos novos com status OK, cor certa e seco.
- **Coop v6**: parâmetros no `StrokeBegin`, relógio no `Commit`, ladrilho de umidade em todo
  `CommitTile`; o convidado não grava umidade nem anda o relógio (`SetWetStateFromHost`).
- "Secar Tinta da Camada / de Todas" no menu de contexto (`core/wet_paint_dry`), fora de sala.
  Testes `WetPaint` (9 casos) e `CoopDocument` [1b].
- **Medição** (programa ligado ao `draw_engine`, traço de 120 pontos sobre tinta molhada,
  `dry_pickup` 0,5, ms por carimbo, melhor de 3, duas rodadas):

  | Tamanho | Pincel desligado → ligado | Patch desligado → ligado |
  |---|---|---|
  | 64 px | 0,047 → 0,054–0,055 | 0,027–0,035 → 0,040–0,045 |
  | 200 px | 0,38–0,40 → 0,44 | 0,18 → 0,26–0,27 |
  | 600 px | 1,13–1,18 → 1,31–1,43 | 1,19–1,21 → 1,48–1,61 |

  Três ajustes medidos chegaram a isso (antes, o ligado custava até 2×): depósito em paralelo a
  partir de 8 ladrilhos (com o limite 4, 200 px piorava: 0,34 contra 0,27 em série); célula que já
  tem o máximo do carimbo é pulada; com `dry_pickup` 1 o plano nem é lido.
- **Memória**: um ladrilho de umidade por ladrilho tocado (traço de 200 px por 2048 px: desfazer
  4,0 → 8,0 MB). **Faixas em 8 bits**: com `dry_pickup` 1 é igual ao desligado; o dither não foi
  necessário.
- Limites: no coop, desfazer não devolve a umidade (ADR §6). A fita não grava umidade; o dedo não
  usa a tinta molhada. O relógio anda também em traço com a tinta desligada e no traço refeito
  pela forma automática (F26), que seca um passo a mais.

### F21i — Um `.drawbrush` por pincel (2026-12-11; fechada em 2026-12-16)
Os pincéis customizados ficam em `<config>/brushes/<id>.drawbrush`, mais `palette_order.json`.
Ponta, quadros e textura vão **dentro** do arquivo. `io/brush_store` (sem Qt) e
`io/brush_manager_disk.cpp`.
- Gravação atômica só do pincel que mudou (com `.bak`); depois a ordem; por último os removidos.
  Ilegível é lido do `.bak`; sem cura vira `.corrupt`. Entrada da ordem com pasta ou `..` é
  ignorada. Migração do `draw_brushes.json` na 1ª abertura (o JSON vira `.bak`).
- **Pacote `.drawbrushes`** (`io/brush_pack`): cabeçalho e **um** fluxo zlib nível 9 com os
  `.drawbrush` inteiros. Tetos: 1024 pincéis, 256 MB descomprimidos, 128 MB de arquivo; entrada
  ruim é pulada. "Importar" aceita o pacote; a paleta tem "Exportar Pincéis Personalizados".
  Tamanho medido: os 12 pincéis reais do usuário 17 797 B → 1 156 B; 10 pincéis com ponta macia de
  128 px 132 → 95 KB, de 512 px 1,35 → 1,24 MB; ponta granulada não comprime (1,95 MB). A
  alternativa (máscaras já comprimidas dentro) perde com pontas grandes (128 px: 116 KB). Gravar
  0,3 ms e ler 0,1 ms para os 12.
- **Nada mais grava PNG (2026-12-16):** editor (`ForgetMaskFiles`), importação de
  `.drawbrush`/`.drawbrushes`, de `.abr`/`.gbr`/`.gih`/`.kpp`/`.bundle` (`BrushTipFromQImage`) e
  "Importar Textura" deixam a máscara só no preset. `brush_mask_png.*` saiu; `ImportBrushFile` e os
  `Build*Presets` perderam o `tips_dir`. Pincel antigo que aponta para um PNG continua abrindo.
- Testes `BrushEditorEngine/BrushStore` e `BrushPack`; `BrushEditor`, `AbrImport` e
  `KritaBrushImport` conferem a máscara no preset e nenhum arquivo ao lado.
- Limites: a janela do zlib é 32 KB (ponta grande repetida entre pincéis não é deduplicada);
  exportar é "todos os personalizados"; "pincel procedural guarda só a receita" não foi feito.

### Editor de pincel, blocos 1–7 (o bloco 5 é a F21e)
1. Ponta animada com quadros aleatórios ou em sequência (base das correntes).
2. Textura editável e procedural; receita guardada só quando não é imagem fixa.
3. Ponta procedural.
4. Variação de cor (HSV) por carimbo ou por traço.
5. **F21e** — sensores com curva (pressão, inclinação, velocidade, distância, direção, sorteio).
   Azimute ficou para depois.
6. Miniatura do carimbo e do traço.
7. Fita (renda, galão, corrente): a imagem é dobrada ao longo do traço, com cobertura máxima por traço
   para não escurecer nas dobras.

Regra comum: sorteios novos usam gerador próprio ou entram no fim, para não mudar pincéis antigos; campo
novo no fio é anexado no fim e validado.

### F26 — Forma automática
Segurar parado no fim do traço vira reta, elipse, círculo, retângulo, quadrado, triângulo ou
quadrilátero em perspectiva. A decisão sai do `timestamp` dos eventos (I8); o timer só mostra o aviso.
O 1º Ctrl+Z devolve o traço livre. Sem prévia da forma e com pressão constante.

**F21 fechada em 2026-12-16** (editor de pincel completo, pedido de 2026-12-09): F21a–F21i e os
blocos 1–7. Gate de toda sub-fase: parâmetro novo no padrão = traço bit a bit (GoldenReplay sem
regenerar); pincel antigo abre igual; prévia e canvas geram os mesmos pixels.

### F34 — Organizar pincéis e favoritos (F34a–F34f, 2026-12-14 a 2026-12-20)
Pedido do usuário em 2026-12-09. Só interface e preferências: não muda pixels nem o coop.
- **F34a** (2026-12-19): arrastar a célula do preset (`application/x-draw-brush-preset-id`) para
  um botão da faixa muda a sub-ferramenta (`BrushPaletteWidget::MovePresetToCategory`); sobre outra
  célula do mesmo tópico, reordena (`BrushManager::MovePreset`, `palette_order.json`).
- **F34b — Ícone** (2026-12-20): `icon_key` no META do `.drawbrush` (ícones do tema,
  `ui/brush/brush_icon_options.hpp`) ou imagem importada crua no chunk `ICON` (teto de 256 KB).
  São exclusivos; se vierem os dois, a chave ganha. Sem ícone = amostra do traço.
- **F34c — Favorito na barra** (2026-12-20): arrastar um pincel para a área livre da barra cria o
  atalho; arrastar para fora remove; pincel apagado some. Ids estáveis no apêndice `DRAWFAV1` do
  `settings.bin` (32 ids). O que não cabe na altura vai para o menu "…".
- **F34d — Nome inteiro na paleta** (2026-12-14): `BrushCellLabelLines`, 1 ou 2 linhas pela
  métrica da fonte, com "…" só no que sobrar.
- **F34e — Uma lista só, reordenável** (2026-12-20): `ToolStripEntry`
  (`ui/tool_panels/tool_strip_order.*`); ordem no apêndice `DRAWSTR1` (64 entradas, CRC). A barra
  nunca perde uma ferramenta fixa.
- **F34f — Menu do atalho e aba "Barra de ferramentas"** (2026-12-20): botão direito abre o menu;
  atalho de teclado por pincel (`toolbar_shortcut` no META), recusado se for Tab/Espaço, de uma
  ação de fábrica do app ou de outro pincel. Vale enquanto o pincel estiver na barra.
- Testes: `BrushOrganization` [2]/[3]/[9]/[10]/[11] e `TestCellLabelLines`; `BrushFavorites` (13
  verificações). GoldenReplay sem regenerar.
- Limites: o gesto real do `QDrag` não é automatizado (o teste manda o MIME e o drop); presets
  **embutidos** não são gravados em disco, então trocar o tópico de um embutido vale só na sessão;
  arrastar uma fixa para fora não faz nada. Extras que não entraram: no ROADMAP.

## Desempenho e testes até a F20

Medido em Release, Ryzen 9 7900 limitado a 1–2 threads quando indicado. Tudo com **mesmos pixels** de
antes. Não verificado em máquina fraca de verdade nem no Windows.

| Mudança | Ganho típico |
|---|---|
| Fim de traço não reconstrói o painel de camadas (o que a linha mostrar entra em `LayerRowState`) | 12 camadas: 11–30 → 3 ms |
| Composição só do trecho carimbado (`LastDirtyTileRects`) | camada de baixo de 12: ~4 → 0,03 ms |
| Mesclagem em SSE2: Normal, os outros modos, máscara, recorte e cor de camada | 2 a 7× na recomposição |
| Autosave não regrava documento igual; snapshot divide ladrilhos (cópia na escrita) | 80–200 ms na UI → < 0,2 ms |
| Miniatura de camada não copia ladrilhos | fim de traço 4–5 → 2 ms |
| Tela repinta só a vizinhança do carimbo | caneta a 400%: 0,88 → 0,07 ms |
| Anel do cursor repintado em faixas | pincel grande ampliado: até 9× |
| Varredura de ladrilho transparente (dica de pixel + SSE2) | consulta 3× mais rápida no vazio |

Decisões que valem a pena lembrar:
- **Cópia na escrita**: escrever por `GetTile` não-const copia o ladrilho dividido (por isso não é
  `noexcept`). O snapshot é só leitura e deve ser solto na thread que edita, entre eventos.
- **Dica, não cache**: `IsCompletelyTransparent()` confere um pixel lembrado, e resposta velha nunca
  pode apagar ladrilho com desenho.
- Cada `*Reference` das mesclagens é a especificação do caminho SSE2.
- Threads: quem espera o pool conta todos os núcleos; um item só roda em quem chamou. Carimbo normal e
  dedo grande não ganharam com isso.
- Cursor: faixas só com zoom acima de 100%, sem giro e com anel grande; em 100% o retângulo é mais
  barato, e girado o Qt não pinta o recorte igual ao todo (até 3/255).
- Vista girada: `DrawTileSeams` cobre as emendas entre ladrilhos. Em zoom 100% o deslocamento é
  arredondado uma vez, senão sobra 1 px de papel.

Testes, Windows e organização:
- **Testes em grupos**: 3 executáveis (`test_suite_ui`, `net`, `engine`), cada teste ainda uma entrada
  do CTest em processo próprio; pequenos se juntam com `draw_suite_group`. Build Debug: 9,6 → 1,8 GB.
- **Testes mais rápidos**: esperar pela condição, não por tempo fixo; comparar documentos com
  `canvas_pixel_hash.hpp`; testar encerramento sem rodar o laço de eventos.
- **Pacote Windows e antivírus**: o `.exe` ganhou ícone, `VERSIONINFO` e perdeu símbolos de debug;
  assinar o executável é o que resolve de vez.
- **Organização**: formulários em `src/ui/forms/`, janela principal em `src/ui/main_window/`, e
  `src/ui` dividida por assunto. `Program/devtools/` é local, fora do git.

## F22 — Liquify suave em várias camadas (F22a–F22d, 2026-12-17)

Contrato, limites declarados e o que falta (Wine, F22e, meta de fluidez) estão no ROADMAP.

- **F22a — Motor** (`core/liquify/`, sem Qt): `liquify_field` (campo esparso, nós a cada 4 px, em
  blocos de 32 KB), `liquify_brush` (empurrar, girar, encolher, inflar, restaurar e suavizar, 8 a
  2000 px; cada carimbo **compõe** com o campo; sem seno/cosseno da biblioteca), `liquify_warp` +
  `liquify_sampling` (reamostragem em inteiros, até 12 threads) e `liquify_session` (N camadas,
  original por `ShareTiles`, desfaz gesto a gesto até 32, aplica como UM passo com `PushCompound`).
  A máscara deforma junto; a umidade, pelo pixel mais próximo. Se outro caminho mexe no documento
  com a sessão aberta, ela é aplicada antes (`HistoryManager::SetBeforeChangeHook`).
- **F22b — Ferramenta** (`ToolId::Liquify`, `ToolCategory::Deform`, `tool.liquify` sem tecla de
  fábrica; `ui/canvas/canvas_liquify_handler.*`): Enter, trocar de ferramenta ou de documento
  aplica; Esc cancela; Ctrl+Z volta um gesto. Respeita seleção e bloqueios.
- **F22c — Várias camadas**: os alvos de mover e transformar (F39a), ou "Todas as visíveis"
  (`CollectVisibleRasterTargets`; pedido do usuário). Bloqueada e Linework ficam de fora (decisão
  do usuário); oculta dentro do alvo deforma junto.
- **F22d — Coop**, sem mudar o protocolo: ladrilhos prontos por `DELTA_SUBMIT`, um delta por
  camada, aplicado ao soltar. `LiquifySession::Rebase` refaz a prévia sobre o que a sala escreveu.
- Testes: `Liquify` (núcleo, hash fixo em [13]), `LiquifyUi`, `CoopLiquify` (4 cenários em TCP
  local). G7: `core` 157 → 162 (cinco constantes nomeadas de `liquify_brush.hpp`).

Medição (2026-12-17, Release, `liquify_bench_probe`; só o núcleo; canvas 4000×3000, cada camada com
2048×2048 px pintados, gesto Empurrar de 60 eventos de 12 px; média por evento, pior entre
parênteses). Campo da sessão: 0,25 a 0,59 MB.

| Camadas | Pincel | Uma thread | Até 12 threads | Aplicar | Passo de desfazer | Pico de RAM |
|---|---|---|---|---|---|---|
| 1 | 100 px | 0,25 ms (0,42) | 0,26 ms (0,63) | 0,8 ms | 4 MB | 25 MB |
| 1 | 500 px | 4,56 ms (5,15) | 1,86 ms (2,70) | 1,8 ms | 9,5 MB | 33 MB |
| 4 | 100 px | 0,95 ms (1,58) | 0,32 ms (0,90) | 2,6 ms | 16 MB | 86 MB |
| 4 | 500 px | 17,84 ms (20,22) | 2,99 ms (3,94) | 6,7 ms | 38 MB | 115 MB |
| 12 | 100 px | 2,67 ms (4,69) | 0,52 ms (2,65) | 8,8 ms | 48 MB | 246 MB |
| 12 | 500 px | 51,91 ms (56,59) | 6,57 ms (9,94) | 19,3 ms | 114 MB | 328 MB |

## F23 — Balde inteligente

Detecta olhando outras camadas e escreve só na ativa. Código em `tools/bucket_*`.
Com as opções no padrão, os pixels são os mesmos de antes.

- **F23a**: respeita o bloqueio de transparência.
- **F23b**: tolerância, borda suave e expandir/contrair, guardadas entre sessões.
- **F23c**: origem camada atual, visíveis ou **referência** (compositor único; marca desfazível, num bit
  livre do `.draw` e no coop).
- **F23d**: fechar vãos de até 32 px.
- **F23e**: gestos arrastar e laço, com um desfazer por gesto.
- **F23f**: varinha mágica com a mesma detecção e opções próprias. A varinha detecta por padrão em
  **todas as visíveis** (o caso comum: linha numa camada, cor noutra); **camada atual** e
  **camadas de referência** continuam escolhíveis no painel.

Limites: referência oculta não conta; a varinha não tem borda suave; no laço, fechar vãos só com a caixa
descrita abaixo.

- **Laço: fechar formas abertas (2026-12-16).** Caixa "Fechar formas abertas", só no modo Laço
  (`BucketSettings::lasso_close_gaps`, no bit alto do byte do gesto; build anterior volta ao
  Clique). `ForEachSealedRegion` (`tools/bucket_detect.cpp`) veda o pintável uma vez para o laço
  inteiro. Desligada, o laço é o de antes. Testes 5 e 6 de `BucketGestures`. Não medido num laço
  grande (é um `SealGaps` sobre a caixa do laço).

## F24 — PSD: abrir e salvar (2026-12-14)

- **Leitor** (`io/psd_reader.*`, `psd_layer_parser.*`, `psd_channel_decoder.*`): RGB, cinza,
  indexado, CMYK e bitmap em 1/8/16 bits; RAW, PackBits, ZIP e ZIP com predição; camadas, pastas
  (`lsct`), nome Unicode, opacidade, recorte, visibilidade, trava de transparência, máscara e
  imagem achatada. 16 bits pelo bloco `Lr16`. Camada que passa da borda é recortada ao canvas;
  seção de camadas corrompida abre a imagem achatada com aviso no log.
- **Arquivo grande**: o PSD é mapeado na memória (`io/mapped_file.*`), sem teto de 512 MB (784 MB:
  11 camadas em 608 ms); o limite por canal é o do formato (30000² em 16 bits), conferido contra o
  que o arquivo guarda (ZIP ≤ 1032:1, PackBits ≤ 64:1); os arquivos de antes abrem 5–20% mais
  rápidos. Limite: arquivo encurtado por outro
  programa durante a leitura derruba o processo no Linux (SIGBUS).
- **PSD do SAI**: opacidade pelo `iOpa` (produto com a do registro); modo novo
  `BlendMode::LinearLight` (`lLit`, o Shade/Shine do SAI); Adição, Sombra, Subexposição e Luz
  linear com a opacidade antes do corte (`BlendMath::CompositeFadeThenClamp`); a Sombra virou
  Queimar linear (`lbrn`). Modo novo `BlendMode::Hue` (`blend_row_recolor.cpp`, SSE2 igual à
  referência). `lumi` abre como Normal. **Muda** o resultado das camadas Sombra/Adição/Subexposição
  translúcidas dos `.draw` já salvos.
- **Gravador** (`io/psd_writer.*`, `psd_layer_writer.*`, `psd_layer_record_writer.*`,
  `psd_format.hpp`): RGB 8 bits, pastas, modos de luz com a opacidade no `iOpa`, máscara invertida,
  imagem achatada com alfa e sem papel, montada faixa a faixa. Aviso antes de salvar
  (`ui/document/save_format_warnings.*`): Linework, Binário, Cor da Camada, papel não branco; lado
  > 30000 px recusado. "Salvar" de documento aberto de `.kra`/`.sai`/`.webp` vai para "Salvar
  como".
- Testes `PsdReader` e `PsdWriter` (conjunto `FileReaders`).

| Medição (2026-12-14) | Resultado |
|---|---|
| Escrita por trecho de linha (PSD 2700×4800 de 104 MB; sintético 5000² com 10 camadas) | 751 → 414 ms; 2070 → 901 ms, mesmos hashes |
| Erro médio por canal contra a imagem achatada, 11 PSDs de ilustradora | Lainuura 50,4 → 0,37; Simon Archer 8,4 → 0,25; Arillyth 10,6 → 0,21; Britte 3,7 → 0,38; Lilim 32,35 → 0,12; 9 de 11 abaixo de 0,4 |
| Mistura 256², opacidade 0,6 | Adição 0,109 → 0,106 ms; Sombra 0,133 → 0,116; Subexposição 0,168 → 0,144 |
| Abrir → salvar → reabrir os 11 PSDs | 0 camadas diferentes; achatada = composição (erro 0); 0,6–1,5 s por arquivo (Lainuura 3670×4500, 11 camadas: 540 ms, 76 MB contra 78 MB do original) |

Conferido fora do DRAW: ImageMagick, PIL e Krita leem os arquivos (a camada Binária vai como
Normal, com aviso). O que falta (PSB, 16 bits na gravação etc.) está no ROADMAP.

## F25 — Máscara de camada: primeira versão (2026-12-12; em estado inicial)

O usuário avaliou em 2026-12-13 que ainda precisa de muita edição: a frente segue aberta no
ROADMAP, com as decisões e os limites.

- **Por que "quanto esconde":** mover, redimensionar e recortar tratam área vazia como zero; com o
  alfa lido como "quanto aparece", deslocar esconderia faixas. Nenhum arquivo gravado trazia
  máscara, então não houve migração.
- Compositor: `HideRowAlpha` (SSE2 e referência) em `render/blend_row_source.cpp`. Medido (camada
  2048², um trabalhador, melhor de 9): com máscara 8,05–8,93 → 8,22–8,43 ms; sem máscara
  1,47–1,87 → 1,48–1,63 ms. Sem diferença mensurável.
- Núcleo (`core/layer_mask.*`): criar, criar pela seleção, excluir e aplicar, um item de desfazer
  cada. Histórico: `old_mask_tiles`/`new_mask_tiles`/`mask_toggle`.
- Motor: `BrushEngine::SetPaintsMask`; o carimbo leva o alfa da máscara em direção a 255 −
  luminância da cor (`brush/brush_tile_stamper_mask.cpp`, `StampTile_MaskValue`). Desligado, o
  caminho é o de antes.
- Painel de camadas: botão da máscara na linha e itens no menu de contexto.
- Correções que vieram junto: o desfazer do Mover devolve a máscara; mesclar abaixo leva as
  máscaras em conta; o conta-gotas não lê o que a máscara esconde.
- **Ctrl+T (2026-12-15):** o gesto guarda o id da camada (`TransformTool::TargetLayerId`; antes
  resolvia `ActiveLayer()` na hora, reproduzido no teste 6 do `LayerMaskUi`); a máscara vai junto
  com a mesma matriz (`CaptureLayerPlanes`/`PlaceLayerMask`, teste 5); a tinta molhada do trecho
  seca.
- Testes `LayerMask` e `LayerMaskUi`.

## F28–F30 — Conforto

- **F28 — Ver em preto e branco** (`Ctrl+Shift+K`): filtro só na apresentação (I7); não muda pixels,
  arquivo nem conta-gotas.
- **F29 — Janela de referência**: imagem com zoom, giro e conta-gotas, sem tocar no documento.
- **F30 — Cores recentes e paleta de imagem** (`DRAWPLT1`). Arrastar com Alt só registra a cor final.

Junto vieram vários diálogos e a janela principal em Qt Designer (`.ui`), e o `startmain.cpp` dividido
por assunto. Em `.ui`, o QSS do tema usa o nome `cancelBtn`, atribuído no código.

**Cores recentes (2026-12-17 e 2026-12-19):** regras em `agents/09_color_system_specialist.md`; a
aba virou painel próprio (`DockRecentColors`). Corrigido: a gravação atrasada das preferências
regravava o arquivo inteiro e apagava o que outra janela tinha gravado
(`UserSettingsStore::SaveDelayedFields` troca só os campos dela). Corrigido em 2026-12-19: o painel
piscava ao encolher (`ColumnsThatFit` usa a largura do `QScrollArea` com a barra sempre
descontada). Testes `RecentColorsUi`, `UserSettings` [8], `ColorPalette` [4]. Limite: com duas
janelas, a lista é a da última que gravou.

## F36 — Atalhos de conforto (2026-12-12)

- **F36a — Setas movem**: ações `Nudge*` no registry (1 px; Shift = 10 px, `kNudgeStepPx`/
  `kNudgeLargeStepPx`), `CanvasKeyHandler::Nudge` e `TransformTool::Nudge`. No Ctrl+T os toques
  entram no mesmo passo de desfazer. Testes `ShortcutsUi` [6], `ShortcutRegistry` [10],
  `ToolsSuite` [5].
- `TransformTool::Cancel` devolve os ladrilhos guardados no `Begin`, byte a byte (antes recolava
  imagem pré-multiplicada e `ShortcutsUi` falhava 3 em 10 execuções; depois, 20 seguidas passaram).
- **F36b**: `BrushSizeDown`/`BrushSizeUp` no registry com `[`/`]` (passo multiplicativo
  0,85/1,18); vieram junto dureza (`Shift+[`/`Shift+]`) e densidade (`1`…`0`). A nota da
  F12 que lista `[`/`]` entre os atalhos fixos é anterior a isto.
- **F36c — Ctrl+Alt + arrastar**: `CanvasBrushDragHandler`, `NavMode::BrushAdjust`. Vertical =
  tamanho (20 px de tela = um passo de `]`), horizontal = **densidade** (0,5% por px), folga de
  4 px por eixo. Sentido de cada eixo em Preferências → Teclas e caneta (anexo de entrada do
  `settings.bin`, v2). Teste `BrushDragUi`.

## F38 — Visibilidade em grupos aninhados (2026-12-13)

Ocultar o grupo de cima não ocultava o que estava dentro. `ResolveEffectiveLayerState`
(`core/layer_tree.*`) sobe por `ParentFolderId()` até a raiz, com teto `kMaxFolderDepth` e sem
repetir pasta. Usado em `Renderer::ResolveTileLayers`, `CollectVisibleActiveTiles` e
`Canvas::SampleCompositedPixel`. **Decisão: a opacidade é o produto da cadeia inteira** (com grupo
dentro de grupo e opacidade abaixo de 100% no de cima, a imagem mudou). Nenhum campo novo em
arquivo nem no coop. Testes `LayerTree` e `GroupGesturesUi` [1]; passam no Wine (2026-12-14).

## F39 — Mover e transformar grupo / várias camadas (F39a–c em 2026-12-13; F39d em 2026-12-16)

- **Alvos** (`CollectGestureTargets`, `core/layer_tree.*`): a camada ativa e as marcadas no painel;
  onde uma é grupo, entra tudo o que está dentro, subgrupos incluídos
  (`CanvasSelectionHandler::SetLayerSelectionProvider`).
- **Um passo de desfazer por gesto**: `HistoryType::Compound` e `BeginBatch/EndBatch`;
  `DocumentTransaction::Commit` empilha um passo mesmo tocando várias camadas.
- **Mover** (`tools/move_tool.*`): o mesmo deslocamento em todos os alvos, com máscara e umidade.
- **Ctrl+T** (`tools/transform_tool_group.cpp`): a prévia é a composição dos alvos
  (`Renderer::ComposeTileStraight`); no Confirm cada camada é transformada com a MESMA matriz. As
  camadas continuam separadas (caminho A).
- **Coop (F39d)**, sem mensagem nova: um `DELTA_SUBMIT` por camada. O gesto só começa se quem o
  faz pode editar todas as camadas e nenhuma tem máscara. O Ctrl+Z da sala desfaz o gesto inteiro
  (`CoopUndoUnits`, `net/coop_undo_units.hpp`).
- Decisões: camada **oculta** dentro do alvo viaja junto; **bloqueada** fica; **Linework** fica de
  fora; ordem de baixo para cima. A opção C (nó não destrutivo) ficou adiada, no ROADMAP.
- Testes `GroupGesturesUi` (mesmos bytes da transformação camada a camada), `CoopGroupGesture`,
  `CoopEditUi` [6].
- Limites: no Ctrl+T a umidade não acompanha (seca); na sala, se outra pessoa mexer numa das
  camadas, o desfazer dela é recusado e o das outras vale.

## F40 — Pincéis por tópico e tags: primeira entrega (2026-12-12)

`BrushPreset` ganhou `tool_category` (ids estáveis `pen`, `brush`, `eraser`...; desconhecido cai em
Brush, `core/tool_category.hpp`) e `tags` (até 16, 32 caracteres), no `META` do `.drawbrush`.
Embutidos separados por tópico. Paleta com busca por nome/tag sem acentos
(`brush_palette_filter.cpp`) e filtro por tag; criar nasce no tópico aberto, importar continua em
Pincel. Editor com **Sub-ferramenta** e **Tags**. Preset de borracha não vira o "último traço" do
E. Teste `test_brush_organization`. O resto da F40 está no ROADMAP.

## F41 — Guias e simetria (F27 e F31; 2026-12-12 e 2026-12-17)

- **Régua e perspectiva (F41c/F41d).** Ferramenta **Régua** (`ToolId::Ruler`, categoria `Guide`;
  atalhos `tool.ruler` e `paint.toggle_guide`, sem tecla de fábrica). Tipos: régua reta (traços
  paralelos à régua), régua livre (`GuideKind::RulerOnLine`, o traço corre sobre a régua) e
  perspectiva de 1, 2 e 3 pontos (a direção é a linha de fuga mais alinhada, decidida depois de
  6 px e travada). Modelo em `tools/stroke_guide.*`; canvas em
  `ui/canvas/canvas_guide_handler.*`. O encaixe é uma chamada em
  `CanvasStrokeHandler::ProcessStrokeInput`, antes do `StrokePoint`: motor, replay e coop recebem
  o ponto já encaixado. Teste `GuideUi`.
- **Simetria local (F41e).** Espelhos, quatro cantos, radial (2 a 16) e espelho livre
  (`SymmetryMode::FreeLines`, 1 a 8 linhas) em Propriedades [Régua]; atalho
  `paint.toggle_symmetry`. Cada cópia tem um `BrushEngine` próprio
  (`ui/canvas/canvas_symmetry_handler.*`, `tools/stroke_symmetry.*`), na ordem original → cópias.
  Um gesto = um passo. Teste `SymmetryUi`.
  Medição (2026-12-12, Debug `-O3`, caneta de 10 px, 61 pontos, 346 carimbos, melhor de 5): 1
  traço 2,07 ms · 2 traços 2,81 · 8 traços 7,68 · 16 traços 13,64 (~0,75 ms por cópia).
- **Simetria na sala (F41f, 2026-12-17, protocolo 9).** A cópia virou tipo do motor
  (`brush/stroke_copy.*`); `STROKE_BEGIN` leva o centro e as cópias; o anfitrião (`CoopAuthority`)
  tem um motor por cópia e fecha o gesto num commit só. Testes `CoopSymmetry` e `SymmetryUi` [7].
- Limites e o que falta (replay, régua curva, board): no ROADMAP.

## F42 — Exportação: PNG transparente e camada por camada (2026-12-16)

- **F42a**: diálogo "Exportar Imagem" (`ui/dialogs/export_dialog`, `ui/document/document_export.cpp`)
  com formato e "Fundo transparente" (só PNG); última escolha no apêndice `DRAWEXP1`
  (`io/user_settings_export_io`). **Correção achada:** o papel nunca entrava na exportação (o
  compositor o apagava); agora entra depois, por baixo (`PutPaperUnder`, `io/image_exporter.cpp`).
  GoldenReplay e o golden do Linework **não foram regenerados**: pedem "sem papel" explicitamente.
- **F42b**: decisões do usuário — escolher no diálogo (visíveis, todas ou selecionadas), pasta
  vira prefixo no nome, cada arquivo como aparece (opacidade e máscara aplicadas, em Normal),
  liberado na sala. Motor em `io/layer_export` (`PlanLayerExport`, `RenderLayerToRgba`,
  `ExportLayersToFolder`). A pilha dos arquivos recompõe a imagem com diferença ≤ 2 por canal.
  Teste `ExportUi`.

## F43 — Seletor de cor em vários formatos (F43a–F43d, 2026-12-13)

`ColorWheelShape` no apêndice `DRAWCLR1` (`io/user_settings_color_io.*`). Geometria sem estado em
`ui/color/color_wheel_geometry.*`, pintura em `color_wheel_paint.cpp`, menu e arraste em
`color_wheel_shapes.cpp`. Os sliders RGB/HSV ficam debaixo da roda; o painel tem as abas Roda,
Navegador e Recentes. Cor pelo teclado: seis ações editáveis (`ColorWheelWidget::StepColor`, passo
de 5° ou 5%). Decisões: triângulo em HSV com orientação fixa; **esfera** cromática (matiz no
ângulo, saturação no raio) com barra de valor; quadrado com barra de matiz ao lado. Teste
`ColorWheelShapes`. G7 da `ui`: 1175 → 1141.

## F44 — Redimensionar o canvas: primeira versão (2026-12-12)

`Canvas::ResizeCanvas`, `Canvas::SetDPI`, `CanvasAnchor` (`core/canvas_resize.cpp`); retrato em
`CropCanvasData` (`CaptureCanvasSizeSnapshot`/`ApplyCanvasSizeSnapshot`,
`HistoryManager::RecordCanvasResize`); `ui/canvas/canvas_resize_handler.cpp`,
`ui/document/document_resize.cpp` e a ação **Imagem → Tamanho do Canvas...** (`NewCanvasDialog`
reusado). Crescer revela área transparente; diminuir recorta raster, máscara e umidade no pixel;
Linework é re-rasterizado. Bloqueado em sala. Testes `CanvasResize` (14 casos) e `UiInteractions`.

## F45, F48 e F59 — Entrada da caneta (2026-12-12 e 2026-12-14)

Nenhuma foi conferida em mesa de verdade: seguem abertas no ROADMAP.
- **F45 — Windows Ink**: `InputDiagnostics` (`ui/canvas/canvas_input_filter.cpp`,
  `DRAW_INPUT_LOG=1`); `CanvasWidget::event` descarta `Touch*` e `ShouldIgnoreMouse` descarta o
  mouse vindo de `TouchScreen` e a cópia da caneta (só clique/arrasto: o hover do Ink chega como
  mouse e move o anel); `DisableWindowsInkFeedback` (`ui/common/windows_ink_feedback.cpp`, só
  `_WIN32`). Teste `InputFilter`.
- **F48 — Modificadoras e botões da caneta**: `ModifierSettings` e `PenButtonSettings` em
  `io/user_settings_input_io` (anexo `DRAWINP1`); `CanvasWidget::ModifierHeld`,
  `CanvasPointerHandler::HandlePenButton`, `KeymapManager::Trigger`; aba "Teclas e caneta". Decisão
  do usuário: botão direito da caneta = Nenhum de fábrica, o do meio = Mão. Botão lateral nunca
  pinta. Teste `PenButtonsUi`.
- **F59 — WinTab**: `InputSettings::use_wintab` e a caixa "Usar WinTab" (só no Windows);
  `ApplyWinTabPreference` chama `QWindowsApplication::setWinTabEnabled`; `draw_ui` liga
  `Qt6::GuiPrivate` apenas em `WIN32`.

## F46 — Abrir documentos `.kra` do Krita (2026-12-15)

`io/kra_reader.cpp` + `io/kra_tile_decoder.cpp`, ligados ao `FileManager::OpenDocument`. As camadas
do Krita são ladrilhos 64×64 em LZF ou crus (RGBA/RGBA16/GRAYA/GRAYA16); o XML é lido em `io/`, sem
Qt. Abre dimensões, DPI, camadas de pintura, pastas aninhadas, nome, visibilidade, opacidade,
travar transparência, modos de mesclagem por tabela (desconhecido = Normal) e a máscara de
transparência. Camadas vetoriais, de filtro, de preenchimento, clone e de arquivo ficam de fora
com um aviso único ao abrir (`DrawLoadReport::unsupported_items`, `ui/document/open_warnings.cpp`).
Somente leitura. Teste `KraReader` (sintético com pasta, máscara, Multiply, ladrilhos NONE e LZF;
zip corrompido). O teste do resto do gate está no ROADMAP.

## F47 — Digitar o valor nos sliders do pincel (2026-12-13)

`SliderValueEdit` (`ui/tool_panels/slider_value_edit.*`): caixa de 58 px no lugar do rótulo, em
**todas** as linhas de `ToolPanelSections::BuildSliderRow`. Enter ou sair aplica; Esc, vazio ou
inválido volta; depois de aplicar o foco sai da caixa. O tamanho é digitado em px
(`ToolPanelWidget::OnSizeTyped`), com vírgula ou ponto, limitado a
`kMinBrushSizePx`–`kMaxBrushSizePx`. Teste `BrushValueTyping`. Não conferido com o app aberto nem
no Wine.

## F49 — Curva de pressão global da caneta (2026-12-14)

**Uma curva só**, para todas as mesas, com até 8 pontos, no modelo dos sensores do pincel
(`brush/pressure_curve.*`, sem Qt). Fábrica = reta, que devolve a pressão sem conta (bit a bit);
presets Suave e Firme. Aplicada em `CanvasPointerHandler` só nos eventos de mesa; "caneta
encostada" segue sendo a pressão crua > 0. Anexo `DRAWPRS1` no `settings.bin`. Preferências →
Pressão da caneta, com campo de teste. Teste `PressureCurveUi`. Não conferido numa mesa de verdade
nem no coop com duas máquinas.

## F50 — Abrir recente (2026-12-13)

Submenu no menu Arquivo (`ui/main_window/recent_files_menu.*`) com os últimos **10** caminhos e
"Limpar lista", no apêndice `DRAWREC1` (`io/user_settings_recent_io.*`). Abrir, Salvar como e
Importar imagem alimentam a lista; arquivo sumido sai com aviso. Documento recebido de sala não
entra. Teste `RecentFilesUi` (o Salvar como não é coberto).

## F51 — Girar e espelhar o documento (2026-12-15; menus em 2026-12-19)

- `Canvas::Reorient(CanvasOrientation)` (`core/canvas/canvas_reorient.cpp`); o item de desfazer é
  o retrato do redimensionar. Cinco itens no menu Imagem. Só a folha inteira; guias, régua e
  simetria ficam onde estão. Testes `CanvasReorient` e `CanvasReorientUi`.
- **Coop (2026-12-16), decisão do usuário:** na sala é **local**: vira giro/espelho da **vista** de
  quem aplicou, com aviso; a folha e o histórico não mudam.
- **Clique direito no canvas (F51b):** `canvasContextMenuRequested` no soltar do botão direito sem
  arrasto (4 px de tolerância; com traço aberto não abre); `StartMain::ShowCanvasContextMenu`.
  Teste `CanvasContextMenu`.
- **Espelho ao cruzar a alça no Ctrl+T (F51c):** `DragCornerScale`/`DragEdgeScale`
  (`transform_geometry.cpp`) avisam quando a escala fica ≤ 0 e o quadro passa a ser desenhado pela
  matriz (`quadToQuad`); matriz singular cai no caminho de 1 px. Teste `TransformMirror`.

## F52 — Mesclar visíveis e achatar imagem (2026-12-13; coop em 2026-12-16)

`MergeLayers` (`render/layer_merge.*`) e os itens do menu Camadas (`layer.merge_visible`,
`layer.flatten`, sem tecla de fábrica). Compõe por `Renderer::ComposeTileStraight` numa camada
raster nova no topo; um passo de desfazer. **Decidido:** em Mesclar visíveis as ocultas ficam; em
Achatar são descartadas; Linework vira pixels; o papel não entra. **Coop (protocolo 8):** pedido ao
Host (`LayerOpKind`), aceito só se quem pede pode editar todas as camadas que sairiam; não entra no
desfazer cooperativo. Testes `LayerMerge`, `GroupGesturesUi` [7], `CoopMergeSession`.

## F53 — Contorno de traço e de grupo (2026-12-15)

- **Base**: `core/border_effect.hpp` (`BorderEffect`; `AlphaAt` governa a queda no pincel e no
  compositor). Desligado por padrão: traço e composição bit a bit os de antes.
- **Pincel**: grupo "Contorno do Traço" do catálogo, no preset e no coop (protocolo 7). O motor
  estampa a borda antes da tinta e a recorta pela cobertura do traço (`brush_engine_border.cpp`).
  Cerdas e pintura na máscara ficam de fora.
- **Grupo e camada**: `Layer::Border()` é efeito vivo; `Renderer::AddOutlinedRef` isola o conteúdo
  e aplica a distância euclidiana exata de `render/group_outline.cpp` (silhueta em meia cobertura,
  1 px de antisserrilhado). Vale para pasta e para camada comum.
- **Ao riscar**: `PendingDirtyTiles::Grow` cresce o trecho sujo por `CanvasOutlineReachPx` (0 sem
  contorno). Custo da transformada durante o traço não medido.
- Apêndice `DRAW_BORDER_1` no `.draw`; um passo de desfazer por pasta; coop `kEditBorder`.
- Testes `BorderStroke`, `GroupBorder`, `CoopBorder`, `GroupOutlineRepaint`.

## F60 — Quadro de referências estilo PureRef (2026-12-14)

`ui/dialogs/reference_board`: itens com imagem, centro, escala e giro próprios. Abrir vários
arquivos, colar e arrastar (PNG/JPG/BMP/WebP/GIF, e a imagem achatada de `.kra` e `.ora`).
Arrastar o fundo move o quadro; roda dá zoom no cursor; **Ajustar** e **100%**; Ctrl+roda muda o
tamanho da imagem, Ctrl+Shift+roda gira; **Pegar cor** e Alt+clique. Sem atalho de teclado novo. O
menu Visualização chama **Referências**. Teste `ReferenceImage`.

## F62 — Painéis do pincel separados (2026-12-15)

O painel Ferramentas virou quatro `QDockWidget` (**Ferramentas**, **Estabilizador**, **Básico**,
**Mais**) e a barra vertical "Ícones das ferramentas" (`ToolBarTools`). Visualização → Painéis liga
cada um e tem "Arrumar painéis como de fábrica". O arranjo é o `saveState()` de sempre; layout
antigo abre com os painéis novos no lugar de fábrica. Código: `tool_panels/tool_panel_page.*`,
`tool_panel_parts.cpp`, `WindowLayoutBuilder::SetupBrushPartDocks`. Teste `ToolPanelDocksUi`. Não
verificado no Wine nem com tema diferente do padrão.

## F63 — Preenchimento por laço (2026-12-16; era a F53 da lista de 2026-12-12)

Quarto modo do Balde, "Forma à mão" (`BucketGesture::Shape = 3`). Decisão do usuário: **borda
suave**. Cobertura em `tools/polygon_coverage.cpp` (regra par-ímpar, exata na horizontal, 16
subamostras na vertical); escrita por `WriteBucketCoverage`. Sem antisserrilhado dá os mesmos
pixels de laço + Preencher Seleção (hash). Um gesto = um passo; coop pelo delta do balde. Medição:
forma de ~3800 px com 6000 pontos em 4000×4000, `-O2`, 192 → 37 ms com o índice por linha. Teste
`BucketShape` (7 casos).

## Desempenho e testes (dezembro de 2026)

O que ficou em aberto está nas pendências do [`ROADMAP.md`](ROADMAP.md). Máquina: Ryzen 9 7900.
Salvo indicação, build `Desktop_Debug` (`-g -O3 -march=x86-64-v2`) e tudo com os **mesmos bytes**.

### Linha de base de desempenho (medida em 2026-12-13)

`DRAW --bench <cenário>`, mediana de 5 rodadas (3 nos de 8000²), ms **por evento da caneta**.

| Cenário | Fase | p50 | p95 | p99 | faixa do p50 |
|---|---|---|---|---|---|
| `small` (1920×1080, 4 camadas, 60 px) | carimbo | 0,24 | 0,37 | 0,43 | 0,22–0,27 |
| | composição | 0,12 | 0,25 | 0,65 | 0,09–0,14 |
| `large` (8000², 12 camadas, 60 px) | carimbo | 0,93 | 1,28 | 1,38 | 0,92–1,02 |
| | composição | 0,18 | 1,60 | 1,76 | 0,16–0,21 |
| `huge` (8000², 12 camadas, pincel 5000 px) | carimbo | 37,6 | 45,6 | 45,6 | 37,3–38,0 |
| | composição | 12,6 | 19,0 | 19,0 | 12,4–12,8 |
| `smudge` (dedo 5000 px, 1 carimbo) | carimbo | 27,8 (o carimbo) | | | |
| `smudge_pigment` (dedo 5000 px, pigmento) | carimbo | 55,1 (o carimbo) | | | |
| `oil_real` (óleo 48 px, 20 px por evento) | carimbo | 0,94 | 1,68 | 1,84 | 0,90–0,96 |
| `oil_real_large` (óleo 400 px) | carimbo | 3,66 | 4,46 | 4,47 | 3,43–3,82 |
| `opacity` (recompor tudo, 12 camadas) | composição | 2,31 | 3,19 | 3,19 | 2,12–2,52 |
| `carry_ink` 64 / 200 / 600 px, desligado | carimbo | 0,11 / 0,75 / 2,56 | | | |
| `carry_ink` 64 / 200 / 600 px, ligado | carimbo | 0,20 / 0,53 / 2,53 | | | |
| `bristles` 64 / 200 / 600 px, desligado | carimbo | 0,11 / 0,80 / 2,69 | | | |
| `bristles` 64 / 200 / 600 px, ligado | carimbo | 0,10 / 0,56 / 2,38 | | | |

Suíte (108 testes, `ctest -j2`): 24,9 s. Abrir a janela principal: 65 ms na primeira vez, ~21 ms
nas seguintes. Fora do orçamento de um evento (5 a 8 ms) só ficam os pincéis de 5000 px.

### Pincel gigante: três rodadas (2026-12-13)

Alvo `--bench huge` (8000², 12 camadas, 5000 px). Pixels iguais: `LargeDabGolden` (seis casos por
hash), `GoldenReplay`, `Bristles`, `ColorBlendPixel`, `TileComposite`, `CompositorLayers`.

1. **Miolo e memória.** Do carimbo, 82% era o laço de mistura por pixel e 17% memória numa
   thread só (CPU do miolo: 2557 → ~1100 ms). Mistura do miolo por tabelas (`brush/brush_tile_stamper_interior.cpp`); a
   partir de 64 ladrilhos, cópias para o desfazer e alocações em paralelo depois do laço
   (`brush_ink_dynamics.cpp`, `SparseGrid::InsertTile`); `alfa / 255` tabelado.
2. **Borda esfumada.** `BlendColorPixel` em SSE2 (`brush_tile_stamper_color_blend.hpp`; referência
   ao lado) e `ConstantAlphaBlender` para a cobertura total fora do miolo, só a partir de 16384
   pixels (`kConstantAlphaMinPixels`; sem o limite, cerdas a 64 px ficavam 31% mais lentas).
3. **Composição.** Cache de projeção por ladrilho (`LockedProjectionCache`, `Renderer::CacheOf`),
   roubo de trabalho (`TileCompositorPool::RunAffine`) e conversão para ARGB32 em SSE2
   (`render/tile_pixel_convert.cpp`). ThreadSanitizer sem avisos nos três caminhos.

| Cenário | Rodada 1 | Rodada 2 | Rodada 3 (composição) |
|---|---|---|---|
| `huge`, carimbo (p50) | 37,6 → 32,1 ms | 30,8 → 24,5 ms | |
| `huge`, composição (p50) | | | 12,8 → 9,8 ms |
| `smudge_pigment` / `smudge` (um carimbo) | 55,1 → 39,5 / 27,8 → 25,7 ms | ruído | |
| `large`, total | carimbo 0,93 → 0,84 ms | 85,9 → 67,7 | 36,0 → 32,3 |
| `small`, total | carimbo 0,24 → 0,21 ms | 13,8 → 11,5 | 7,6 → 6,3 |
| `bristles` 600 px, sem / com cerdas | | 109,7 / 100,0 → 79,8 / 65,8 | 11,9 / 13,9 → 7,9 / 8,6 |
| `carry_ink` 600 / 200 / 64 px, desligado | | 104,4 / 30,8 / 4,2 → 80,7 / 21,1 / 3,3 | |
| `opacity` (1 camada em 12) | | | 44,8 → 14,2 |

Rodadas 2 e 3: medição intercalada contra o commit anterior, total em ms por cenário. **Wine**
(2026-12-13): 108/109; a falha era o `CoopResume`, que já existia e dependia da ordem do Linux (a
reconexão chega antes do aviso de queda, ramo `!from_suspended`). O teste passou a cortar as duas
pontas: Linux 8 de 8, Wine 6 de 6.

### Óleo gigante: a leitura fora da folha (2026-12-18)

Cenários `--bench sweep_oil`, `sweep_oil_real` (folha 3840×2160, pincel de 5000 px, 8 eventos) e
`_big` (8000²), em `render/bench_sweep.cpp`. Com a ponta de cerdas o patch tem 7073 px de lado e o
motor relia 50 milhões de pixels por carimbo numa folha de 8,3 milhões. `SmudgeOutsideCells`
(`brush/smudge_source.{hpp,cpp}`): colunas e linhas fora da folha são calculadas uma vez e
copiadas; divisão dinâmica das linhas (`kSmudgeCoarseRowChunk`).

`sweep_oil_real` **3225 → 1751 ms** (absorção 2162 → 584 ms; p50 por evento 466 → 224 ms);
`sweep_oil_real_big` 12750 → 10095 ms; `sweep_oil` 88 → 69 ms. Bytes iguais: `GiantSmudgeGolden`.

### Traço pesado: a tela acompanha (2026-12-18)

Com o motor mais lento que a caneta, a janela ficava parada até o fim do traço.
- **Motor**: `BrushEngine::SetStampObserver` (`brush/brush_engine_progress.cpp`) avisa depois de
  cada carimbo. Sem observador nada muda.
- **Canvas**: `StrokePresentScope` (`ui/canvas/canvas_stroke_present.*`); passou de 33 ms sem
  mostrar (`kStrokePresentIntervalMs`), repinta ali mesmo. Nenhum evento é atendido no meio. Vale
  também para a forma automática (antes 10,8 s sem repintura; depois 71 repinturas em 11,7 s, maior intervalo 296 ms) e
  para a reta do Shift.
- **Wayland** (`ui/common/window_system_flush.*`): `wl_display_flush` depois de cada repintura
  (sem ele o KWin recebia 4 quadros juntos, 400 ms depois).

| Cenário | Maior intervalo sem repintura | Repinturas no traço | Traço inteiro |
|---|---|---|---|
| Óleo Real 5000 px, 3840×2160, 8 eventos | 1814–1917 ms → 74–87 ms | 0 → 38 | 1814–1917 → 2160–2254 ms |
| Óleo Real 600 px, 80 eventos acumulados | 1512–1663 ms → 37–39 ms | 0 → 43–45 | 1512–1663 → 1569–1624 ms |

O traço gigante ficou ~18% mais demorado no total (38 repinturas de janela inteira); o motor
sozinho não piorou (`sweep_oil_real` 1843–1853 → 1683–1738 ms). Teste `HeavyStrokePresent` (documento igual ao do motor sozinho; falha sem a mudança).

### Traço pesado: a fila (2026-12-18)

`CanvasStrokeQueue` (`ui/canvas/canvas_stroke_queue.*`). Muda QUANDO cada evento é pintado; a
ordem no documento é a mesma.
- Guarda movimento e soltar vindos do sistema (`QEvent::spontaneous`) quando o traço já deixou
  pintura esperando por mais de 12 ms (`kStrokeQueueBudgetMs`); um temporizador de 0 ms pinta
  itens por 12 ms e devolve a vez. O aperto nunca entra na fila.
- Qualquer outra entrada (tecla, aperto, roda, menu, desfazer, trocar de ferramenta ou de
  documento) esvazia a fila antes de ser atendida. Foco, tamanho e ocultação só contam no canvas.
- **Estabilizador**: com movimento guardado, o tique do temporizador é descartado
  (`SwallowTick`). A primeira versão o punha na fila e marcava o traço (19 e 17 tiques no meio do
  traço contra 3 e 0 sem fila). **Lição:** "os mesmos pontos na mesma ordem" inclui os tiques;
  todo teste de equivalência do traço precisa de um caso com estabilizador e o laço rodando.
- **Anel do cursor**: cada movimento guardado leva o anel na hora (`LiveCursor`).
- Opção em Preferências → Teclas e caneta (`InputSettings::stroke_queue`, de fábrica ligada);
  `DRAW_STROKE_QUEUE=0` desliga por cima. Em sala a fila não se forma.

| Cenário | Janela presa pelos eventos | Traço pronto em | Repinturas | Maior intervalo sem repintura |
|---|---|---|---|---|
| Óleo Real 5000 px, 8 eventos | 2370–2425 ms → 43–48 ms | 2370–2425 → 2338–2551 ms | 38 → 47 | 77–84 → 75–83 ms |
| Óleo Real 600 px, 80 eventos | 1649–1880 ms → 14–31 ms | 1649–1880 → 1736–1795 ms | 45–51 → 76–80 | 38–41 → 37–38 ms |

Teste `StrokeQueueUi` (7 casos; peças em `tests/stroke_queue_fixture.hpp`). Não coberto:
`QTabletEvent`, sala, relógio do airbrush parado com fila.

### Pincelada em segundo plano: prova de conceito (2026-12-18)

**Desligada de fábrica** (`InputSettings::stroke_worker`, ou `DRAW_STROKE_WORKER=1`).
- **Motor** (`brush/stroke_worker.*`, sem Qt): uma thread aplica os traços, em ordem, a um
  `BrushEngine` próprio sobre uma cópia que divide os ladrilhos. Resultado e histórico dividem os
  ladrilhos finais com a grade viva (`ShareTilesOf` + `AdoptNewTiles`): ~512 KB a menos por
  ladrilho tocado (~69 MB num traço de 5000 px que toca 135).
- **Canvas** (`ui/canvas/canvas_stroke_worker.*`): silhueta só depois de 120 ms de motor no traço
  em curso; tinta exata 24 ladrilhos a cada 33 ms; um passo de desfazer por traço.
- **Espera a pincelada** tudo o que altera o documento dela (`SetBeforeMutationHook`), desfazer,
  salvar, exportar, fechar, menu, painel de camadas e tecla que não seja só de segurar. **Não
  espera**: roda, zoom, mover a vista, trocar de aba, outro traço de pigmento.
- Salvamento automático só com o canvas parado (`CanvasStrokeHandler::StrokeBusy`).
- Só cobre pincel de pigmento sem airbrush, camada raster, fora de sala, sem simetria, máscara,
  régua nem gravação de sessão.

Medido na janela inteira (3840×2160 pintado, três traços seguidos, 250 pontos a cada 2 ms):

| Pincel | Riscar os três levou | Pior aperto de traço | Tudo pronto em | Maior pausa da janela |
|---|---|---|---|---|
| Óleo Real 600 px | 1553–1583 ms | 0,17–0,19 ms | 1856–1857 ms | 50–74 ms |
| Óleo Real 5000 px | 1630 ms | 0,17–0,22 ms | 4625 ms | 111 ms |

Teste `StrokeWorkerUi` (9 casos; resultado byte a byte igual ao do motor sozinho).

### Óleo Real médio: divisão dinâmica das linhas na absorção (2026-12-18)

No patch de passo 1, `schedule(static)` virou `schedule(dynamic, kSmudgeFineRowChunk)` (a thread
mais lenta levava 1,43 ms por carimbo contra 0,83 de média). Cenário `--bench sweep_oil_real_mid`.

| Cenário | 12 núcleos | 4 núcleos | 2 núcleos |
|---|---|---|---|
| Óleo Real 600 px, 60 eventos (`sweep_oil_real_mid`) | 787–821 → 717–800 ms | 1741–1819 → 1565–1708 ms | 3128–3254 → 2713–2815 ms |
| Óleo Real 400 px (`oil_real_large`) | 86–124 → 75–81 ms | | 317–350 → 283–353 ms |
| Óleo Real 48 px (`oil_real`) | 35–45 → 33–40 ms | | 89–102 → 78–92 ms |

Pela mediana: −9% (12 núcleos), −10% (4) e −12% (2) no pincel de 600 px. Rendimento por núcleos
(1, 2, 4, 8, 12): pincel comum de 5000 px 364 → 207 → 125 → 76 → 80 ms; Óleo Real de 5000 px
15 500 → 8 077 → 4 335 → 2 364 → 1 818 ms. Com 24 threads nenhum melhora.
**Fundo do cenário (2026-12-19):** o fundo chapado fazia o cache por posição acertar quase 100%;
com fundos texturizados (`sweep_oil_real_mid_tex`, `..._tex_hf`) o traço custa +3 a +5% (mediana
602 → 618 e 619 ms).

### Mover camada e grupo: ladrilhos divididos (2026-12-21)

O Mover copiava a grade ao apertar, no histórico e no desfazer. Agora divide o ladrilho
(`SparseGrid::ShareTiles`): `tools/move_tool.cpp` (`CaptureLayers`, `BuildMoveItem`),
`SparseGrid::Translated` e `ApplyGridSnapshotSet` (`core/history/history_operations.cpp`), que vale
para o desfazer de **qualquer** passo de ladrilhos. O arraste sobe o teto da reserva de buffers
enquanto dura (`Tile::SetPooledBufferLimit`, até 2048): 17–22 ms dos ~24 ms por evento eram criar
os ladrilhos de destino. O Ctrl+T também divide os ladrilhos no
retrato de antes (`SnapshotGridRegion`; não medido à parte). Mesmos hashes; suíte 58/58.
Medido com `move_bench_probe 2 4096` (2 camadas cheias de 4096², `-O3`, três execuções):

| | Antes | Depois |
|---|---|---|
| Apertar | 47–48 ms | 0,02–0,03 ms |
| Mover em múltiplo de 256 px | 9,5–11,2 ms | 0,03 ms |
| Mover livre (por evento) | 20–24 ms | 13,9–14,3 ms |
| Soltar | 81–86 ms | 0,13–0,17 ms |
| Desfazer | 11,0–11,8 ms | 0,10–0,18 ms |
| Pico de memória | 561 MB | 354 MB |

### Revisão de otimização (2026-12-12, medida)

- **Expandir/encolher seleção com canto redondo** (`core/selection_morph.cpp`): o quadrado de
  mesmo raio decide os pixels longe da borda. Seleção irregular 2000², `-O2`: +64 px 331 → 71 ms;
  −64 px 352 → 65 ms; +16 px 86 → 18 ms. Máscara bit a bit igual.
- **Redimensionar e recortar sem copiar as camadas** (`SparseGrid::ShareTiles`). 6 camadas cheias
  de 4000²: gravar 227 → 0,1 ms; desfazer 131 → 0,1 ms; refazer 28 → ~0 ms.
- **Histórico conta ladrilho dividido uma vez** (`CropCanvasData::Bytes`): 768 → 384 MB contados
  no mesmo cenário (antes o passo passava do teto de 512 MB e apagava o anterior).
- **Miniatura da ponta em cache** (`CachedTipThumb`): 300 ícones com ponta de 512 px, 38 → 1,3 ms.

### Tentado e recusado

Medido e não aplicado. Ler antes de repetir a tentativa.

| Tentativa | Data | Número medido | Veredicto |
|---|---|---|---|
| Memo exato de `DecodeMix` | 2026-12-09 | ~28% de acerto | o custo da chave comeu o ganho |
| Subir os limiares de thread da mistura só no Regular (`carry_ink` 64 px) | 2026-12-11 | 0,205 → 0,250 ms/evento | piorou |
| Patch reduzido no Óleo Real; LTO; remover ladrilho vazio no meio do traço | antes da F20 | mais lento; sem ganho; há leitores a auditar | não aplicados |
| Cópia da projeção em cache como alvo (`huge`) | 2026-12-13 | custava 8 ms | descartada |
| Mais threads no dedo gigante (12 → 16 ou 23) | 2026-12-18 | −12%; depois 1724 contra 1742 ms | nada |
| Cache de cores maior (256 → 4096 / 65536 entradas) | 2026-12-18 | −6% / −16% | não resolve |
| Espaçar os carimbos do dedo gigante (`kSmudgeMaxStepDiameterRatio` 0,025 → 0,05 / 0,1) | 2026-12-18 | 1751 → 957 / 699 ms | cópias-fantasma à vista (7 a 20 níveis por canal) |
| `DecodeMix` em linha no laço | 2026-12-18 | 1782 contra 1742 ms | nada |
| `EncodeMemo` maior (4096 / 16384 entradas) | 2026-12-18 | 1707 / 1587 ms (−9%) | Óleo Real 400 px piora 31–32 → 35–38 ms; dedo pigmento 39–42 → 45–51 ms |
| Não atualizar os cantos do patch; threads em espera ativa | 2026-12-18 | −4%; sem ganho | cantos já são baratos |
| Desligar o cache por posição (`kMaxEncodedCacheCells = 0`) | 2026-12-19 | 681 / 893 / 905 ms (+13% / +44% / +46%) | o cache se paga |
| Bandas do patch em `int16` (`DRAW_SMUDGE_BAND_INT16`) | 2026-12-19 | patch 34,9 → 23,3 MB; +12% (685 contra 613 ms) e +14% (719 contra 630); +17% de instruções | mais lento e muda ±1 em 0,19% dos canais (0,75–0,78% dos pixels) |
| Copiar os blocos da translação do Mover em 4 threads | 2026-12-21 | 24,3 / 24,8 / 21,7 ms | a cópia não era o gargalo |
| Simetria entregando ao desfazer só com ladrilho novo | 2026-12-21 | 84–99 → 83–96 ms | sem diferença |
| Scratch reutilizável no carimbo (três vetores no heap) | 2026-12-21 | `tiny`: 3,23 → 2,94 ms, depois 3,26 → 3,25; `small` 12,84 → 12,71 | ganho não se reproduziu |

Notas: a conta de pigmento por pixel do dedo gigante se divide em voltar para cor 28%, ponta e
textura 20%, cache de codificação 14%, amostra do patch 12%, arredondar 11%, misturar 8% e dither
8% (não há um desperdício só). Do scratch ficou o cenário `--bench tiny` como sonda; se o assunto
voltar, medir contagem de alocações e olhar `bands`/`owner`/`band_modified`. Na quantização, a
hipótese do L3 não fechava (`cells_` sozinho tem 20 MB); auditoria com `--dump-canvas` e
`Program/scripts/compare_canvas.py`.

### Suíte de testes: conjuntos por família (2026-12-14)

`draw_suite_member(<grupo> <Conjunto> <Nome> arquivo.cpp)`: os testes pequenos da mesma família
dividem uma entrada do CTest e um processo (lista no `AGENTS.md`). `test_suite_tools` e
`test_suite_brush_import` substituíram quatro executáveis próprios.

| | Antes | Depois |
|---|---|---|
| Entradas no CTest | 111 | 48 (os mesmos 120 testes) |
| Executáveis de teste | 10 | 8 |
| Linux, em série | 28,4 s | 28,1 s |
| Linux, `ctest -j2` | ~19 s | ~19 s |
| Wine, suíte inteira | 614,8 s | 296 s |

- **Wine:** os testes dividiam `%APPDATA%\test_suite_ui`; o despachante (`suite_main.cpp.in`)
  apaga as pastas de dados antes de cada teste, só no Windows.
- `PerfMonitor` com relógio injetável (~1,4 s → 0,06 s). `tests/event_wait.hpp`: os `WaitUntil`
  de coop deixaram de girar a 100% de CPU (10,3 → 4,5 s de CPU). `CoopBroadcast` e `CoopResume`
  esperam o RTT inicial em vez do `joined`; os outros com o mesmo padrão dependem da drenagem.
- Deixados como estão: testes que esperam relógio de propósito e os de robustez por força bruta
  (`DrawIOBuffer`: 5047 truncagens e 400 corrupções em 1,1 s).
