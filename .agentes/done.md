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

### Linework: cortar em qualquer ponto e editar na linha (2026-12-30)
- **Corte exato.** `ControlNode` ganhou direções opcionais (`tangent_in`, `tangent_out`); vazias, a curva é a
  Catmull-Rom de antes, bit a bit. `linework_cut.*` as fixa só onde os vizinhos não dariam a mesma curva. Medido em
  900 traços: só pôr o nó na linha desviava até 72 px, e dividir até caber pedia uns 40 nós a mais por corte; com
  as direções, a mesma curva com 1 nó novo em cada ponta. Também acaba com o desvio que o corte por trecho dava.
- **Borracha com três modos**: traço inteiro (padrão), entre dois nós, só onde passar (com tamanho). O gesto se refaz
  sempre do traço original (`LineworkEraseWork`), uma vez por quadro. `Ctrl` usa o outro modo naquele gesto; modo e tamanho ficam
  no `settings.bin` (anexo próprio, no fim).
- **Edit**: puxar a linha cria um nó; `Shift` move o traço; `Ctrl` corta na linha e apaga no nó.
- **Ordem de pintura**: o segundo pedaço entra logo acima do primeiro (`AddLineworkStroke` com posição); na sala, o
  pedido leva a posição (protocolo 16, ainda não lançado).
- **Arquivo**: as direções vão num apêndice próprio (`DRAW_LWTANG_1`), no fim. Versão antiga abre com a curva
  automática. Sem corte, o arquivo é byte a byte o de antes.
- Testes: `LineworkCut` e casos novos em `LineworkUi`, `LineworkIO`, `CoopLinework` e `CoopE2EUi`.

### Linework: dois toques da caneta e alças de curva (2026-12-30)
- **Defeito**: dois toques da caneta punham outro nó em vez de terminar a curva. O Qt só gera duplo clique para o
  mouse, e o canvas aceita o evento da caneta. Agora `LineworkOps::TakePenDoubleTap` o reconhece (intervalo do
  sistema, 16 px de tela). Tocar tremendo no Edit também não move mais o nó.
- **Curvar**: puxar ao pôr o nó, fechar no primeiro nó, alças no Edit e quina/curva. Tudo em cima de
  `tangent_in`/`tangent_out` (`linework_handles.*`): arquivo e sala não mudaram.
- **Amostras**: com direção fixa, a quantidade sai do comprimento dos pontos de controle, não da corda; senão uma
  curva longa entre nós próximos sairia facetada. Sem direção fixa, nada mudou.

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
- Seguem fixos, fora do registry: Enter/Esc (confirmar/cancelar), Espaço (pan) e Ctrl/Shift/Alt segurados.

### Atalhos do canvas no registry (F12, 2026-12-30)
O canvas não tem mais lista própria de teclas: Ctrl+Z/Y/T/G/C/V/X/A/D, Ctrl+Shift+Z/I, Ctrl++/- e Del
vêm do `ShortcutRegistry`, e o `KeymapManager` dispara as QActions de menu (vale também com o canvas
destacado). Teclas que só existiam no canvas entraram como padrão: `Ctrl+0` (segunda de ViewReset),
`Ctrl+=`/`Ctrl+_` (zoom), `Backspace`/`Alt+Backspace` (apagar/preencher) e `F3`/`F9` em
`ViewPerfMonitor` (ação nova). Com Shift segurado, `+`/`-`/`=`/`_` casam pelo símbolo. Testes
`ShortcutsUi` [9] e [10], `ShortcutRegistry` [1] e [7b]. O rodapé do HUD mostra a tecla atual. Ao abrir as
preferências gravadas, a tecla que a pessoa escolheu ganha do padrão de fábrica de outra ação: sem
isso, quem usava F3, F9, Backspace, `Ctrl+0` ou `Ctrl+=` em outra coisa a perderia ao atualizar.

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

### F26b — Forma automática ajustável sem soltar a caneta (2026-12-30)
Pedido do usuário em 2026-12-26. Reconheceu a forma, a prévia dela aparece com a caneta ainda encostada.
- **Mover estica** (`brush/stroke_auto_shape_stretch.*`, sem Qt): largura e altura a partir do centro, nos
  eixos da tela; retângulo e elipse inclinados esticam nos próprios eixos, sem entortar. Na reta o começo
  fica parado e a ponta segue a caneta. Shift mantém a proporção (na reta, ângulos de 15°). Círculo vira
  elipse e quadrado vira retângulo.
- **Soltar aplica; Esc desiste** e fica com o traço à mão. Soltar sem sair do raio de tremor
  (`kHoldRadiusScreenPx`) dá os mesmos pixels de antes.
- **I8:** sem ajuste, quem decide continua sendo o `timestamp`. Com ajuste vale o que a pessoa viu e
  arrastou. Os movimentos do ajuste não entram no traço à mão, e desfazer segue em dois passos.
- **Traço atrasado (fila):** a forma só aparece depois de o traço alcançar a caneta.
- **Prévia leve:** 0,5 a 1,4 ms por quadro com pincel de 6 a 1500 px (janela de 800×600, sem placa).
- **Canto limpo:** a forma automática usa a mesma chegada ao canto da ferramenta Formas
  (`AppendSideIntoCorner`, em `brush/stroke_auto_shape_detail.hpp`). Muda os pixels só de formas com canto;
  reta, círculo e elipse saem como antes. Tinta além dos lados num retângulo com pincel de 4 px (soma de
  alfa): 516 → 0; esticado, 194 → 0. O tempo dos pontos encolhe junto, para o sensor de velocidade não
  ver uma parada em cada canto.
- Testes: `AutoShape` (seis formas, quatro direções, folha girada e espelhada), `AutoShapeUi`.

**F21 fechada em 2026-12-16** (editor de pincel completo, pedido de 2026-12-09): F21a–F21i e os
blocos 1–7. Gate de toda sub-fase: parâmetro novo no padrão = traço bit a bit (GoldenReplay sem
regenerar); pincel antigo abre igual; prévia e canvas geram os mesmos pixels.

### F34 — Organizar pincéis e favoritos (F34a–F34f, 2026-12-14 a 2026-12-20)
Pedido do usuário em 2026-12-09. Só interface e preferências: não muda pixels nem o coop.
- **Extras (2027-01-01).** Atalhos "Pincel favorito 1" a "10" em Preferências → Atalhos, sem tecla de fábrica
  (`ShortcutAction::Favorite1..10`): seguem a posição na barra, não o pincel, e a dica do favorito mostra a tecla.
  Ícone desenhado à mão: "Desenhar ícone..." na aba Barra de ferramentas abre `BrushIconDialog` (folha de 128 px,
  cor, borracha, espessura, desfazer e prévia no tamanho real). O PNG vai no mesmo chunk `ICON` da imagem importada;
  abrir de novo continua o desenho. Testes: `BrushFavorites` [15], `ShortcutsUi` [2b], `BrushOrganization` [11b].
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
  **Conflito de atalho (2026-12-24):** o editor comparava só com as teclas de fábrica (recusava a que
  o usuário liberou e aceitava a que ele já usava), as Preferências não olhavam os pincéis, e
  "Duplicar Pincel" e a importação criavam dois donos para a mesma tecla. A regra ficou num lugar só
  (`ui/brush/brush_shortcuts`), usada pelo editor, pelas Preferências, pela importação e pela barra;
  em conflito que já existe, a tecla fica com o programa e a dica do pincel avisa. Testes:
  `BrushFavorites` [14] e `ShortcutsUi` [4].
- **Pincel de fábrica alterado (2026-12-26):** o que se mudava num embutido (ícone, atalho, tags,
  tópico, ajustes) sumia ao fechar, porque o armazenamento pula `is_builtin`. Agora os que diferem
  do código vão para `<config>/brushes_builtin` (mesmo formato; `io/brush_manager_disk.cpp`) e
  substituem o embutido na abertura; os intocados continuam vindo do código. "Voltar ao Pincel de
  Fábrica..." no menu da paleta desfaz. Teste: `BrushOrganization` [15].
  **Ordem e exclusão (2026-12-26):** `<config>/palette_layout.json` (`io/brush_palette_layout.*`)
  guarda a ordem de todos os pincéis, por id, e os de fábrica excluídos, que antes voltavam ao
  reabrir. Pincel desconhecido do arquivo (versão nova) aparece depois do que o antecede no código.
  "Trazer de Volta Pincéis de Fábrica Excluídos" no menu da paleta os põe no fim, como saem de
  fábrica. Teste: `BrushOrganization` [16].
- **Mesclagem recusada avisa (2026-12-26):** pasta, Linework embaixo, sem camada abaixo ou nada para
  mesclar/achatar não faziam nada em silêncio. `LayerPanelWidget::mergeRefused` leva o motivo à barra
  de status e ao aviso do canvas; na sala, a recusa do Host já avisava. Teste: `GroupGesturesUi` [8].
- Testes: `BrushOrganization` [2]/[3]/[9]/[10]/[11] e `TestCellLabelLines`; `BrushFavorites` (13
  verificações). GoldenReplay sem regenerar.
- Limites: o gesto real do `QDrag` não é automatizado (o teste manda o MIME e o drop); arrastar uma fixa para fora não faz nada. Extras que não entraram: no ROADMAP.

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

**Modos e controles a mais (2026-12-25, pedido do usuário).** Cristais, Borda, Distorção, Inércia e Ajustar.
- Cristais e Distorção usam ruído preso ao canvas (`liquify_noise`, só inteiros e contas básicas): mesmo gesto,
  mesmos pixels. Distorção e Inércia partem de 0, e o hash antigo ([13]) não mudou.
- Borda aperta contra o eixo do último trecho andado; ir e voltar pela mesma linha reforça, não anula.
- Inércia: o gesto fica aberto até 36 passos de 33 ms (`StartCoast`/`CoastStep`); a velocidade é a dos últimos
  80 ms. Na sala o gesto só vai quando ela termina.
- Ajustar multiplica o campo guardado (`LiquifyField::Scaled`), então vai e volta sem perda; é um gesto do desfazer.
- As caixas de Força e Dureza passaram a acompanhar o slider (ficavam paradas no valor antigo).
- Testes: `Liquify` [17] a [19] e `LiquifyUi` [9].
- Medido em Release, 1 camada, média por evento (`liquify_bench_probe`): pincel de 500 px, Empurrar 1,7 ms, com
  distorção 2,1, Cristais 2,2; de 2000 px, 10,0, 13,6 e 17,3 ms. Ajustar: 5 ms (500 px) e 14 ms (2000 px).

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
  Clique). `CollectSealedRegions` (`tools/bucket_detect.cpp`) veda o pintável uma vez para o laço
  inteiro. Desligada, o laço é o de antes. Testes 5 e 6 de `BucketGestures`. Não medido num laço
  grande (é um `SealGaps` sobre a caixa do laço).
- **Fechar vãos não depende de onde se clica (2026-12-26).** Clicar perto da linha, ou num lugar mais
  estreito que o vão, desistia de vedar e a tinta ia para a folha toda; as pontas finas ficavam sem
  tinta e um pouco dela passava pela abertura. Agora o clique sobe para o meio do lugar
  (`SealedStartFinder`), a vedação usa o maior raio que cabe ali, e a área volta até a linha
  disputando os pixels com as vizinhas (`ReclaimToLine`), parando no meio da abertura. Vale para
  balde, varinha e laço. Com "Fechar vãos" em 0, tudo igual. Testes 7 e 8 de `BucketReference`.
  Num lugar mais estreito que o vão (mecha, ou a própria linha para trocar a cor), só contam como
  vizinhas as áreas onde o vão inteiro cabe (`WideNeighbors`); senão a forma seria pintada em pedaços.
  **Medido** (folha 6000² com 1156 círculos, `-O2`, antes → depois): clique num círculo, vão 8 e 32 px:
  110 → 111 ms e 189 → 198 ms; clique no fundo: 194 → 187 ms e 204 → 364 ms; laço de 2950²:
  185 → 152 ms e 254 → 210 ms.
  **Limite:** passagem mais estreita que o vão dentro da própria forma ainda separa as duas partes.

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

- **PSB, 16 bits e contorno (2027-01-02).** O `.psb` abre e salva pelo mesmo leitor e gravador: `PsdVariant` diz quais
  campos de tamanho têm 8 bytes e que a tabela do PackBits tem 4 por linha. O canvas do DRAW vai a 100000 px, então um PSB
  maior é recusado. Em 16 bits (só na exportação) os valores são os mesmos de 8 (`v * 257`), os canais vão em zip com
  previsão e as camadas ficam no bloco "Lr16".
  - O contorno de camada e de pasta, que antes sumia **sem aviso**, vai como Traçado externo (`lfx2`, descritor em
    `psd_descriptor`) e volta. Borda suave ou largura quebrada são arredondadas, com aviso. Traçado por dentro, no centro,
    em degradê ou em outro modo continua avisando como efeito que o DRAW não faz.
  - A Cor da Camada tem duas cores e nenhum par no PSD: vai aplicada nos pixels (antes o arquivo saía sem ela).
  - Conferido fora do DRAW: ImageMagick abre os oito arquivos de prova (PSD e PSB, 8 e 16 bits), com camadas iguais em 8 e
    16; o Krita desenha o contorno igual, mas recusa PSD de 16 bits que tenha máscara e ignora o recorte. Photoshop: não
    conferido.
  - Testes: `PsdWriter` (as quatro combinações, contorno, cor, PSB de 30001 px, arquivo cortado e com byte trocado).

## F25 — Máscara de camada: primeira versão (2026-12-12) e segunda (2026-12-22)

- **Máscara no `.sai2` (2027-01-01).** Antes o arquivo saía como se a máscara não existisse, e o que ela escondia
  reaparecia. Agora sai aplicada (a da camada e as das pastas em volta; a desativada não esconde), sem mexer no
  desenho aberto, e o aviso ao salvar diz isso. O `IOFormats` cobrava o pixel sem a máscara; passou a cobrar o pixel
  com ela, e ganhou o teste 2b.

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

### Segunda versão (2026-12-22): visível, ocultável e desativável

- **Na tela** (`ui/canvas/canvas_mask_overlay.*`, só vista, I7): com o pincel na máscara, o que ela
  esconde aparece em vermelho; `Ctrl+Shift+M` oculta, e a escolha fica no `settings.bin`
  (`DisplaySettings::mask_tint`). `Ctrl+Alt+M` troca o desenho pela máscara em
  cinza. Ladrilhos em 8 bits, só os visíveis, refeitos só quando mudam.
- **Desativar** (`Layer::SetMaskActive`, `MaskHides()` = o que o compositor pergunta): reversível, um
  passo de desfazer (`HistoryItem::mask_active`). Grava no `.draw` por apêndice opcional
  (`io/draw_io_mask.*`, depois do de contorno; sem máscara desativada o arquivo é byte a byte o de
  antes) e no `.psd` pelo bit 1 das flags da máscara, lido e escrito.
- **Miniatura** na linha da camada (`ui/layers/layer_mask_chip.cpp`): clique pinta nela, Shift+clique
  desativa, Alt+clique mostra só a máscara.
- **Operações novas:** criar escondendo tudo, inverter, esconder ou mostrar a seleção e selecionar o
  que aparece. No submenu "Máscara de Camada".
- **Balde, degradê, preencher e limpar** escrevem na máscara quando ela é o alvo
  (`tools/write_target.hpp`), com a mesma regra de cor do pincel.
- Medido (build de depuração, folha 1920×1080 a 30%, pincel de 300 px, 3 repetições de 120 eventos):
  mediana por evento 0,54–0,55 ms sem o vermelho e 0,61–0,70 ms com ele; quadro inteiro 0,16–0,21
  → 2,0–2,2 ms. Miniatura: 0,013 ms.

### Na sala do Draw Coop (2026-12-22, protocolo 11)

- A máscara é um segundo **plano** da camada no fio e nas tabelas do Host (`net/coop_plane.hpp`):
  versões, conflito, confirmação, fila, conferência e reenvio passaram a valer por plano, sem tabela
  nova. Regras em `agents/16_coop_protocol_spec.md` §6g.
- O estado (sem, ligada, desativada) viaja com os ladrilhos, no `COMMIT` e no `DELTA_SUBMIT`. No
  `LAYER_TREE` ele chegaria separado deles, e um atraso mostraria a camada sem máscara no meio.
- Saíram os bloqueios de criar, pintar, mover, Ctrl+T e liquify; colar camada com máscara a leva junto
  (antes ela se perdia). Corrigido junto: duplicar ou mesclar uma camada que já tinha máscara ao abrir
  a sala deixava os participantes diferentes.
- `mask_edited` do painel recebe o passo do histórico; por isso inverter ou esconder sem efeito
  devolve `false` em `LayerMaskOps` (não há passo a mandar).
- Testes: `CoopMask` (rede, anfitrião e dois convidados), `CoopLiquify` [máscara], `CoopE2EUi` [6f]
  (duas janelas) e `LiquifyUi` [8].

### Linework, forma automática e balde suave (2026-12-30)

- **Máscara em camada de Linework:** `Layer::TakesPaint()` virou a pergunta única de quem pinta
  (camada comum, ou a máscara quando é o alvo). Com a máscara como alvo a paleta mostra as ferramentas
  comuns; nos traços, as de vetor. Mover e Ctrl+T levam a máscara no mesmo passo de desfazer. "Aplicar"
  não existe (os pixels saem dos traços). Na sala, qualquer camada tem plano de máscara
  (`HoldsTiles`), com desfazer. O `.draw` não mudou: o registro da camada já levava a máscara.
- **Forma automática na máscara:** a forma sai onde o traço saiu (`AdoptOldMaskTiles`).
- **Balde de borda suave na máscara:** `FillRule::MaskValue` leva o valor que já está lá até o da cor,
  conforme a cobertura. Antes a tinta entrava por cima: branco não revelava na borda, e cinza sobre
  área escondida deixava um contorno de 1 px.
- **Corrigido junto:** recortar a folha deixava a máscara no lugar antigo, em qualquer camada
  (`CropLayerMask`, usada também pelo redimensionar).
- Testes: `LayerMask` [7] e [8], `LayerMaskUi` [14] e [15], `AutoShapeUi` [6] e o ciclo do `CoopMask`
  com Linework.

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

**Segurar a seta não apaga mais o desfazer (F36a, 2026-12-24).** Cada toque era um passo com os ladrilhos da camada
inteira de antes e de depois. Medido com `move_bench_probe`, 120 toques (4 s de tecla segurada), limites padrão
(100 passos, 512 MB):

| Camada cheia | Antes | Depois |
|---|---|---|
| 4096² | sobram 3 passos, 408 MB (o resto do histórico se perde) | 1 passo, 132 MB |
| 1024² | sobram 51 passos, 510 MB | 1 passo, 9 MB |

- O passo fica **em aberto** por 1 s (`kOpenStepWindow`, `history/history_open_step.cpp`); o toque seguinte o substitui
  guardando o "antes" do primeiro. Vale para Mover (uma ou várias camadas, com máscara, umidade e seleção) e para o
  contorno da seleção. Continua editável por atalho, e os botões do painel seguem a mesma regra.
- Passo novo quando: passou de 1 s, houve desfazer, outra ação, outras camadas, ou algum ladrilho mudou por fora
  (compara os ponteiros divididos, não os pixels).
- **Limite:** na sala, o desfazer é do anfitrião e segue um por toque (64 por pessoa).
- Testes: `MoveTool` (5b), `ShortcutsUi`, `GroupGesturesUi`; `TransformEdge` confere N toques no Ctrl+T = N px, mesmos bytes.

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
  faz pode editar todas as camadas (com máscara, desde 2026-12-22). O Ctrl+Z da sala desfaz o gesto inteiro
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
- **Régua em elipse e em curva (fim da F41d, 2027-01-01).** Dois tipos novos (`GuideKind::Ellipse` e
  `GuideKind::Curve`), os dois com o traço em cima da guia. As duas viram um `GuidePath`
  (`tools/guide_path.*`, sem Qt): linha quebrada a no máximo 0,05 px da curva, medida por comprimento. O traço anda
  por esse comprimento e entrega um ponto a cada 3 px (`CanvasStrokeHandler::ExtendAlongGuide`), então motor,
  gravação, simetria e sala recebem os mesmos pontos, sem mudar protocolo nem motor. `Follow` só alcança o que está
  perto ao longo do caminho: não pula entre as pernas de um "U". No traço o estabilizador fica desligado (puxaria em
  linha reta, por dentro da curva) e volta no fim; a forma automática não entra. O gesto está em
  `tools/guide_path_edit.*`: elipse de canto a canto com quatro alças; curva centrípeta de até 32 nós, em que clicar
  na linha cria e clicar num nó de dentro tira. A gravação passou a guardar o estabilizador em uso no motor (antes, o do
  pincel). Teste `GuidePathUi`.
  Medição (Debug `-O3`, 800 × 600, melhor de 9): volta de ~1130 px em 12 eventos, guiada contra a mesma à mão com
  377 pontos: 3,9 e 4,1 ms com 4 px; 12,9 e 13,8 ms com 200 px. Repintar um trecho de 60 px: sem guia 0,002 ms, elipse
  0,024, um ponto de fuga 0,039, três 0,099.
  G7: `tools` 58 → 65 e `ui` 1400 → 1401, alta declarada: cinco constantes com nome e três zeros em `GuidePath`.
- **Várias réguas ao mesmo tempo (parte da F41g, 2027-01-01).** `StrokeGuide` guarda uma lista de `GuideRuler`, de
  tipos misturados, e a escolhida. O traço segue a mais próxima do primeiro ponto (`RulerFor`) até acabar; a reta
  conta como a linha inteira, como aparece na tela. Arrastar no vazio cria mais uma (antes trocava a única), e pegar
  numa a escolhe e mostra o tipo dela no painel. Trocar o tipo entre reta e livre muda a escolhida; nos outros casos
  vale para a próxima. Excluir: clique direito (`SheetGuidesMenu::ShowForRulerAt`), botões em Propriedades [Régua] e a
  setinha da Guia. `tools/guide_path_edit.*` virou `tools/ruler_edit.*`, que agora cuida também da reta. "Transformar em
  Régua" acrescenta em vez de trocar. Com uma régua só, e com várias, o traço é igual bit a bit ao feito só com a
  dele. Testes `GuideUi` [6] e `GuidePathUi` [6] e [7]. G7 sem crescimento.
- **Linhas de espelho soltas (F41g, 2027-01-01).** `SymmetryMode::LooseLines`: até 15 `MirrorLine` (lugar e ângulo).
  Decisão: cada linha copia só o traço original, então N linhas dão N cópias e o custo segue a medição da F41e.
  Duas linhas em lugares diferentes não cabem num centro só: `StrokeCopy` ganhou `offset`, zero nos outros modos.
  Ele vai no `STROKE_BEGIN` (validado na leitura), e por isso o protocolo subiu para 17. Gesto, desenho e exclusão em
  `ui/canvas/canvas_symmetry_lines.cpp`; botões em Propriedades [Régua], setinha da Simetria e clique direito na linha.
  Testes: `SymmetryUi` [7] (sala) e [8] (uma linha em pé é igual bit a bit ao espelho comum; três linhas, iguais aos
  traços feitos à mão; excluir não toca o desenho nem o histórico) e `CoopSymmetry` (mensagem). G7 sem crescimento.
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
- **Réguas nas bordas e linhas-guia (F41h, 2026-12-30).** Visualização → Réguas e Guias (`Ctrl+R` as réguas,
  `Ctrl+;` as guias). As réguas (`ui/canvas/canvas_rulers.*`) são irmãs do canvas dentro de quem o hospeda: ele
  encolhe para dar lugar, então elas não cobrem a folha, vão junto para o canvas destacado e, no traço, só
  repintam o marcador do ponteiro (conferido no teste). Com a vista girada, cada uma mostra o eixo que mais
  anda na borda dela. Modelo sem Qt em `tools/sheet_guides.*`; estado, arraste e desenho em
  `canvas_sheet_guide_handler.*`; encaixe em `canvas_sheet_snap.cpp`. Mover e Régua pegam as guias; soltar fora
  do canvas apaga. Encaixam: seleção retangular, recorte, Formas, mover e Ctrl+T (não com o quadro girado, nem
  com a proporção presa); o pincel, não. Recorte, tamanho, giro e espelho da folha levam as guias, também ao
  desfazer (`CropCanvasData` guarda o deslocamento e o giro). Na sala, as do convidado também seguem
  (2026-12-31): o documento novo traz a soma dos deslocamentos (`SheetOrigin`), que vale até para quem caiu no meio.
  A guia trava no meio da folha ao ser arrastada, com aviso na tela, e pelo clique direito vira a régua livre
  (`TurnIntoRuler`, que usa `CanvasGuideHandler::PlaceRuler`).
  **Correção achada:** a ferramenta Recorte não marcava a área com o mouse, só com a caneta.
- **Margens da folha (F41i, 2026-12-30).** Medida por lado em px, mm ou cm, sangria, modelos de fábrica
  (`ui/dialogs/margin_models.*`) e da pessoa (anexo `DRAWGDS1` do settings.bin), no menu e no Novo Canvas, que
  ganhou dois tamanhos de mangá já com sangria. Medidas de mangá: livro B5, corte 182 × 257 e quadro 150 × 220 mm;
  revista B4, corte 220 × 310 e quadro 180 × 270 mm
  ([guia de papel de mangá](https://uptogo.com.tw/?p=1695294)); sangria comum de 3 a 5 mm
  ([Clip Studio](https://www.clipstudio.net/oekaki/archives/149920)). Não é norma: cada gráfica pede a sua. As
  margens de A4, A5 e B5 são escolha nossa.
  G7 de `tools` foi de 57 para 58: é `kMmPerInch` (25,4), constante com nome.
  Testes `SheetGuides` e `SheetGuidesUi` (também `.Gpu`).
- Limites e o que falta (replay, board): no ROADMAP.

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

## F58 (parte) — A borda não escurece mais no Ctrl+T (2026-12-24)

A captura do Ctrl+T guarda a cor como a camada (não pré-multiplicada), mas o `QImage` dizia ser pré-multiplicado.
Ao escalar ou girar, o Qt misturava a borda com o preto do pixel transparente vizinho; na prévia, tinta
semitransparente saía com a cor errada.

Maior desvio de cor na borda de um disco de uma cor só (0 a 255):

| | antes | depois |
|---|---|---|
| borda dura (ampliar, reduzir, girar) | 224 a 230 | 0 a 2 |
| borda macia | 186 a 210 | 1 a 4, só em alfa 1 ou 2 |
| prévia | 141 | 1 |

- `kCaptureFormat` (`transform_capture.hpp`) diz o formato verdadeiro da captura. `Reshape` reamostra
  pré-multiplicado em 16 bits por canal e volta ao formato da camada.
- Só mover (sem escalar nem girar) devolve os mesmos bytes, como antes.
- O arquivo não muda de formato, mas desenhos já transformados com a borda escura continuam como estão.
- **Medido em 4000×4000** (só as chamadas do Qt, fora do DRAW, `-O2`, mediana de 3): confirmar giro de 30° 26 → 60 ms;
  escala para 2000 px 2 → 15; para 5200 px 8 → 34. Prévia em 1920×1080, por quadro: 0,4 → 0,7 ms (zoom 25%),
  2,1 → 2,6 (25% girada), 0,2 → 0,2 (100%), 1,0 → 2,1 (100% girada).
- **Memória, calculada e não medida:** no giro de 30° as duas imagens temporárias de 16 bits somam cerca de 370 MB
  (128 da origem e 239 do resultado), soltas ao terminar.

Teste: `TransformEdge` (conjunto `ToolsUi`), também com o gesto em grupo.

## Mover — desfazer devolve a tinta molhada (2026-12-24)

O Mover levava a umidade junto, mas o passo de desfazer só guardava pixels e máscara: ao desfazer, a tinta voltava e a
umidade ficava no lugar novo, então o próximo traço molhado pegava tinta onde não havia. `BuildMoveItem` agora guarda
também os ladrilhos de umidade (divididos com a camada, sem copiar). Vale para o arraste, as setas e várias camadas.
Camada seca não guarda nada a mais. Teste: `WetPaint` (7), que falhava antes. Na sala, desfazer segue sem devolver a
umidade (ADR 002 §6).

## F40b — Favoritos e usados recentemente na paleta (2026-12-24)

O seletor de tags da paleta ganhou **★ Favoritos** e **Recentes**, que juntam pincéis de qualquer sub-ferramenta
(`brush_palette_lists.cpp`). A busca vale dentro delas.

- **Favorito é o atalho da barra da esquerda (F34c)**, não um segundo conceito: o botão direito no pincel põe ou tira, e
  o que muda num lugar muda no outro. Teto de 32, o da barra.
- **Recentes:** os 10 últimos escolhidos, o mais novo na frente. Escolher um dentro da lista não a reordena na hora: as
  células não trocam de lugar debaixo do ponteiro.
- Escolher uma ferramenta ou um botão da barra volta aos pincéis da sub-ferramenta; um pincel fora da lista também.
- Lista vazia explica como enchê-la. Arrastar dentro delas não reordena a paleta.
- Gravação: apêndice novo no fim do `settings.bin` (`DRAWRBR1`, no formato dos arquivos recentes); um build anterior
  ignora. Só o id usado é avisado, e a preferência soma à lista dela: escolher um pincel ao abrir não apaga a salva.

Testes: `BrushOrganization` (14, com clique e menu de verdade) e `UserSettings`.

## F40c — Prévia do pincel e paleta que reaproveita as células (2026-12-24)

`RebuildGridCells` apagava e recriava um widget por pincel a cada letra digitada na busca, troca de tag ou edição.
Agora cada posição da grade fica com o mesmo widget e só troca de conteúdo (`BrushCellWidget::SetContent`); as que
sobram ficam escondidas e soltam o ícone e a ponta que mostravam.

Medido com `brush_library_probe abrir` (416 pincéis, build Debug, um núcleo, mediana de 3 execuções de 11 rodadas):

| | antes | depois |
|---|---|---|
| atualizar a paleta | 31,2 ms | 0,8 ms |
| digitar uma letra na busca | 30,8 ms | 0,9 ms |
| estreitar a busca e limpar | 33,3 ms | 9,0 ms |
| ir a outro tópico e voltar | 33,1 ms | 9,0 ms |

Abrir a janela não mudou (~66 ms). Teste: `BrushOrganization` (12), que compara cada célula, pixel a pixel, com a de
uma paleta montada do zero.

**Prévia.** Embaixo da grade: carimbo, traço em S e parâmetros (`brush_palette_preview.cpp`), com a mesma miniatura do
editor (`BrushStrokeThumbnail`, motor de verdade).

- Mostra o pincel em uso e acompanha os sliders. Com o ponteiro sobre outro pincel, mostra como ele viria se fosse
  escolhido, com os ajustes guardados (`ToolPanelStateSync::PeekPreset`, que não guarda nem escolhe nada).
- Some nas ferramentas que não pintam. O botão direito oculta ou mostra; a escolha vai no apêndice `DRAWDSP1`, num byte
  que sempre foi gravado zerado (arquivo antigo = à mostra).
- **Custo:** desenha em metade do tamanho (`SetCompact`), 40 ms depois do último ajuste, e só se estiver visível.
  Pincéis de fábrica, um núcleo: mediana 2,0 → 1,0 ms; o mais caro, 60 → 6,4 ms.
- A tinta é sempre escura sobre branco: seguir a cor atual redesenharia a cada movimento na roda de cores.

Teste: `BrushOrganization` (13) e `UserSettings`.

## F40d — Texturas compartilhadas e paletas nomeadas (2026-12-29)

- **Texturas:** `<config>/textures/*.drawtexture` (`io/texture_library.*`), zlib com META JSON (id, nome, tags) e
  máscara 8-bit até 512 px; tetos de 8 MiB/arquivo e 256 texturas, entradas quebradas ou repetidas puladas.
  `BrushPreset::texture_library_id` (até 64 caracteres) aponta para a biblioteca ao carregar o pincel; a cópia
  embutida no `.drawbrush` continua valendo se o id sumir (`io/brush_manager_disk.cpp`). Diálogo
  `TextureLibraryDialog` (importar imagem, nome/tags, excluir, "Usar neste pincel") e botão "Da biblioteca..." no
  formulário de textura do editor.
- **Paletas nomeadas:** arquivo próprio `palettes.bin` (`io/palette_library.*`, bloco `DRAWPAL1`, CRC e limites). Fora
  do `settings.bin` porque ele tem teto de 64 KiB: a biblioteca cheia (~113 KiB) passaria dele e nenhuma preferência
  abriria. Por isso "Restaurar padrões" também não as apaga. Com criar,
  renomear, tags, excluir, importar e exportar no seletor de cor (`ColorPaletteWidget`), mantendo recentes e paleta
  de imagem. Na junção, só a de mesmo conteúdo é pulada; alpha 0 preservado.
- **Ids** de textura e de referência: nome + sorteio (`io/library_asset_id.*`), porque a "Papel" de duas pessoas não é a
  mesma textura e o pincel importado passaria a usar a errada. Nome de arquivo com o CRC do id quando ele tem acento,
  espaço ou maiúscula: dois ids nunca caem no mesmo arquivo.
- Testes: `AssetsLibrary` (motor, 6 casos) e `AssetsLibraryUi` (2 casos). `ColorPalette` ajustado para a nova seção
  vertical.

## F40e — Biblioteca de referências (2026-12-29)

Formato `.drawreference` em `<references>/library/` (`io/reference_library.*`): id, nome, tags, caminho (até
1024 caracteres) e miniatura RGBA até 256 px; tetos de 512 entradas e 2 MiB/arquivo; entradas
quebradas ou repetidas puladas. Decisão: guarda **caminho + miniatura** — caminho sumido mostra a miniatura e o
aviso no diálogo e ao abrir no quadro, sem travar.

`ReferenceLibraryDialog` (dentro de `reference_window`, botão "Biblioteca..."): importar imagem (PNG/JPG/.../KRA/ORA),
editar nome/tags, buscar e filtrar por tag, salvar, excluir, abrir no quadro e arrastar a entrada como URL local
(aceita pelo board e pelo `CanvasDropHandler`); a janela não é modal, senão não haveria onde soltar. Testes: `AssetsLibrary` (caso 6) e `ReferenceLibraryUi`.

## F40f — Pacote `.drawassets` (2026-12-29)

Formato irmão do `.drawbrushes` (`io/assets_pack.*`), que continua igual: um fluxo zlib no nível 9 com pincéis
inteiros, texturas e paletas etiquetados por tipo, mesmos tetos do pacote de pincéis (256 MiB descomprimidos,
128 MiB de arquivo, 2048 entradas) e entrada ruim pulada sem derrubar as outras. Importar em
`ui/brush/assets_pack_ui.*`: grava texturas na biblioteca com id único (remapeia o id no pincel importado),
devolve pincéis e paletas para os donos acrescentarem; textura de mesmo conteúdo é pulada, colisão de id ganha
id novo (e o pincel é remapeado) e paleta repetida é só a de mesmo conteúdo. Exportar todos (pincéis
personalizados + texturas + paletas nomeadas) ou um item (textura selecionada).
Ações no menu da paleta de pincéis e botão "Exportar..." na biblioteca de texturas. Testes: `AssetsPack` (motor,
2 casos) e `AssetsPackUi`.

## F40a — Pincéis abertos só quando usados (2026-12-23)

**Medido** (`brush_library_probe`, novo: 400 pincéis com ponta de 512 px e textura de 256, 79 MB no disco já em
cache, mediana de 3):

| | antes | depois |
|---|---|---|
| carregar os pincéis | 241 ms | 55 ms |
| memória dos pincéis | 132 MB | 79 MB |
| 1ª gravação depois de abrir (mudar um pincel) | **1.363 ms** | 8 ms |

- `BrushTip::FromDeferred`: a ponta sabe o tamanho e guarda os bytes comprimidos; `Mask()`/`Sample()` abrem na
  primeira vez, de qualquer thread, e soltam os comprimidos. Motor, coop e editor não mudaram.
- A 1ª gravação recomprimia todos para comparar com o disco. Agora o carimbo de cada arquivo é anotado ao ler, com
  um hash dos bytes comprimidos (`BrushTip::ContentKey`).
- O ícone da paleta (`TipIconEngine`) só é feito quando a célula é desenhada: o que está fora da rolagem não abre.
- **Arquivo estragado:** a estrutura segue conferida na leitura. Se só os pixels estiverem estragados, isso aparece no
  uso: a máscara vem do `.bak`; sem `.bak`, fica vazia e o DRAW se recusa a gravar por cima do original.
- **Por que os comprimidos ficam na memória:** ler do arquivo na hora do uso gastaria menos, mas o arquivo pode ter
  sido trocado ou apagado (pela própria paleta ou por outro DRAW aberto) e o pincel perderia a ponta.
- Importar (`.drawbrush`, pacote) continua abrindo e conferindo tudo na hora.

Testes: `BrushStore` (11 a 14), `BrushOrganization` (11) e a sonda em `ProbesSmoke`.

## F43 — Seletor de cor em vários formatos (F43a–F43d, 2026-12-13)

`ColorWheelShape` no apêndice `DRAWCLR1` (`io/user_settings_color_io.*`). Geometria sem estado em
`ui/color/color_wheel_geometry.*`, pintura em `color_wheel_paint.cpp`, menu e arraste em
`color_wheel_shapes.cpp`. Os sliders RGB/HSV ficam debaixo da roda; o painel tem as abas Roda,
Navegador e Recentes. Cor pelo teclado: seis ações editáveis (`ColorWheelWidget::StepColor`, passo
de 5° ou 5%). Decisões: triângulo em HSV com orientação fixa; **esfera** cromática (matiz no
ângulo, saturação no raio) com barra de valor; quadrado com barra de matiz ao lado. Teste
`ColorWheelShapes`. G7 da `ui`: 1175 → 1141.

**Barras com cores nos sliders RGB e HSV (2026-12-23).** Cada slider debaixo da roda virou um
`ColorBarSlider` (`ui/color/color_bar_slider`): a barra mostra a cor que cada posição daria, com o marcador
embaixo dela, e clicar leva o marcador direto ao ponto. É um `QSlider`, então teclado, roda do mouse e sinais
seguem iguais. A barra de matiz mostra sempre as cores puras, mesmo quando a cor é cinza. Teste:
`ColorWheelShapes`, caso 9.

**Aba LAB (2026-12-23).** L (0 a 100), a e b (−128 a 127) ao lado de RGB e HSV, com as mesmas barras. A conversão
(`ui/color/color_lab`) usa o branco D50, o do Photoshop, para os números baterem com os de lá. O Lab alcança cores
que a tela não mostra: nelas cada canal fica preso em 0–255 e os sliders ficam onde a pessoa os pôs. A cor do
documento segue em RGB de 8 bits. Teste: `ColorWheelShapes`, caso 10.

**Abas CMYK e B/W (2026-12-23).** O CMYK sai da conta direta sobre o RGB, sem perfil de impressão (ICC): serve
para escolher cor, e os números não são os do Photoshop. No preto as tintas C, M e Y ficam onde estavam. O B/W é
uma barra só, de 0 a 255; numa cor ele mostra a luminosidade (`BlendMath::Luma`), e mexer nele troca a cor pelo
cinza. A linha a mais do CMYK só tira altura da roda com a aba dele aberta (`ColorModelTabs`). A aba em que a
pessoa mexe não é recalculada; as outras acompanham. Teste: `ColorWheelShapes`, caso 11.

**Dica de cor e lupa (F43e, 2026-12-23).** Parar o ponteiro na roda mostra hex, RGB e HSV da cor que o clique
daria ali, sem escolher. Ao arrastar, a lupa (`ui/color/color_loupe`) mostra a cor antiga ao lado da nova, acima da
mão; o botão direito desliga, e a escolha fica no `DRAWCLR1`, num byte que sempre foi gravado zerado (arquivo antigo =
ligada). Dica e clique usam a mesma conta (`HsvAt`). A lupa é filha da janela, não uma janela: no Wayland uma janela
solta não pode seguir a caneta. Teste: `ColorWheelShapes`, caso 12. Falta uma caneta de verdade.

## F44 — Redimensionar o canvas: primeira versão (2026-12-12)

`Canvas::ResizeCanvas`, `Canvas::SetDPI`, `CanvasAnchor` (`core/canvas_resize.cpp`); retrato em
`CropCanvasData` (`CaptureCanvasSizeSnapshot`/`ApplyCanvasSizeSnapshot`,
`HistoryManager::RecordCanvasResize`); `ui/canvas/canvas_resize_handler.cpp`,
`ui/document/document_resize.cpp` e a ação **Imagem → Tamanho do Canvas...** (`NewCanvasDialog`
reusado). Crescer revela área transparente; diminuir recorta raster, máscara e umidade no pixel;
Linework é re-rasterizado. Em sala, ver F44d abaixo. Testes `CanvasResize` (14 casos) e `UiInteractions`.

**Prévia e proporção travada (F44c, 2026-12-23).** O diálogo mostra a miniatura do desenho com a folha nova por cima:
o que sai fica tingido, o que entra aparece como papel, e a âncora vale na hora. Fica no diálogo, não sobre a tela:
o diálogo taparia a folha, e uma folha maior sairia da vista. A conta da âncora é uma só (`CanvasResizeShift`), usada
pelo motor e pela prévia. A trava guarda a proporção de quando foi ligada (ir e voltar não acumula arredondamento);
inverter ou escolher predefinição passa a valer a proporção nova. Teste: `UiInteractions` (1b).

**Na sala (F44d, 2026-12-24).** Só o anfitrião muda o tamanho (`coop_host_resize.cpp`). Protocolo 12: quem está em
versão diferente não entra na mesma sala.
- **Ninguém refaz a conta:** cada convidado recebe o documento inteiro de novo, pelo caminho da volta de queda (F35), e
  por isso o canvas termina igual por construção. O documento é serializado uma vez só, para todos.
- **Continuam:** donos das camadas, espectadores, modo da sala, lugar na sala e a camada ativa de cada um. **Traço em
  andamento** termina antes; fica o que já tinha chegado ao anfitrião.
- **Limites:** o desfazer da sala recomeça vazio e a mudança não tem Ctrl+Z (exceção à I2, com aviso antes de
  confirmar). O convidado perde Ctrl+T aberto e seleção. Ação dele que não chegou a tempo, inclusive a fila de
  quem estava caído, é descartada com aviso, porque as coordenadas eram do canvas antigo. Recortar segue bloqueado.
- **Corrigido junto:** quem caía de novo enquanto recebia o documento inteiro ficava com as camadas presas a um
  participante que os outros não viam sair; depois da recarga, a camada ativa pulava para a do anfitrião; e um Ctrl+T
  aberto seria cancelado por cima do documento novo.

**Senha provada pelos dois lados e conexão cifrada (protocolo 15, 2026-12-25).** Ficha 16 §4.
- CPace (`net/coop_auth`) e canal XChaCha20-Poly1305 por conexão (`net/coop_secure_channel`), com a Monocypher
  4.0.3 em `Program/third_party/monocypher`. O selo entra em `CoopConnection::WriteNow`; filas e pedaços não mudaram.
- Medido: 316 MiB/s para fechar e abrir (Linux), 306 (Wine); a troca da senha custa 0,28 ms nos dois lados somados.
- A prova e o `JOIN`/`RESUME` saem no mesmo envio: no Windows, recusar a senha com dados por ler corta a conexão
  e a recusa se perde.
- Depois de receber o documento inteiro de novo, o convidado mantém o modo da sala e os donos das camadas até a
  lista nova chegar. Antes, pintar nesse instante era recusado na própria camada (`CoopResumeUi` caía por isso).
- **Fim da sala com alguém pintando (2026-12-31).** Na conexão direta, fechar com dados do convidado por ler fazia o
  sistema cortar a conexão; ele perdia o "sala encerrada" e ficava 1 minuto tentando voltar. `TcpTransport::Finish` agora
  só termina o envio (`shutdown`), e joga fora o que chega até a outra ponta fechar. Pelo servidor de salas já era assim.
  Achado pela suíte com o PC carregado (3 de 5 processos). Teste `CoopLastWord`.
- **Gates da 0.3.0 (2026-12-31).** G7 de `ui` foi de 1321 a 1347, e a alta fica declarada: são as coordenadas dos
  desenhos em SVG dos ícones de menu (`menu_icons.cpp`). As outras pastas não cresceram.
- Teste `CoopSecure`: valores oficiais do CPace, quadro alterado/repetido/fora de ordem, escuta, impostor.

**Linework com limites (2026-12-25).** Um traço com nós muito longe ou demais travava ou derrubava quem o pintasse,
pela sala ou por um arquivo.
- Pintar tem limite: `LineworkPaintLimits` (a folha e uma folha de folga) na edição local, só a folha no traço de
  participante. Vale também para apagar, desfazer, mover e Ctrl+T.
- `SampleStrokeNear` calcula só os trechos perto da área; os limites do traço saem dos extremos da curva
  (`StrokeBounds`), sem amostrar. Pixels iguais aos de antes (`LineworkModel`, testes 11b e 11c).
- Linha do ladrilho já coberta é pulada: traço grosso custa menos.
- Na sala, o Host recusa o traço que faria o estado da camada não caber num quadro; antes todos caíam.
- Medido em Debug, Linux: o pior ataque leva 2,1 s (rabisco com 1,9 milhão de pixels de comprimento); os demais, até 0,25 s.
- **Camada grande do próprio anfitrião (2026-12-31).** Desenhando, ou abrindo um arquivo, ele passava de 1 MiB e todos os
  convidados caíam na edição seguinte. O estado agora vai em pedaços (`SplitLineworkState`, `LineworkStateJoiner`),
  até 32 MiB; acima disso o desenho chega certo e só os traços editáveis do convidado ficam os de antes. O pedido de um
  convidado pode levar a camada a 4 MiB. Trocar o modelo inteiro (`LineworkModel::Assign`) deixou de ser quadrático.
  Medido em Debug, com dois convidados na mesma máquina: 5000 traços e 40 mil âncoras em 21 ms (antes, 2 quedas).

Testes: `CoopResize` (crescer com traço aberto, encolher duas vezes com gente entrando, fora do ar, cair no meio),
`CoopResumeUi` [5] (pelo menu, duas janelas) e `NetProtocol`.

## F45, F48 e F59 — Entrada da caneta (2026-12-12 e 2026-12-14)

Conferidas no Windows pelos testadores, com mesas Gaomon e Huion (2026-12-29). O cursor que
demorava a aparecer ao trocar de painel (F45) não voltou a ser relatado; a causa nunca foi confirmada.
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
  - **2026-12-30:** o direito passou a abrir o menu do canvas de fábrica (`PenButtonAction::ContextMenu`),
    a pedido do usuário: com Nenhum o clique era engolido e o menu quase nunca abria. Abre ao soltar, mesmo
    que a mão tenha andado, e nunca no meio de um traço. Nenhum gravado por versão anterior vira o menu
    (bit `kInputOptionKnowsPenMenu`); escolhido depois, fica. Se o soltar do botão se perde, o traço
    seguinte não é mais engolido. Código em `ui/canvas/canvas_pen_button.cpp`.
  - **2026-12-30, botão que chega como mouse:** há driver (visto no Linux do usuário) que entrega o botão
    lateral como clique de um mouse virtual, enquanto a caneta segue mandando `TabletMove`. A mão andando
    contava como arrasto: no log, 6 de 28 cliques não abriram. Com a caneta mandando eventos durante o
    clique, o movimento não cancela (`ContextClickState::pen_moving`). Nesse driver a tabela de botões da
    caneta não vale: o DRAW não tem como distinguir o clique do de um mouse.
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
zip corrompido).

**Arquivos reais do Krita não abriam (corrigido em 2026-12-24).** O teste usava ladrilhos montados com o mesmo engano
do leitor. Num arquivo gravado pelo Krita há **um byte antes dos dados** de cada ladrilho (1 = LZF, 0 = cru); sem ele a
leitura falhava no primeiro ladrilho e a camada ficava vazia, só com uma linha no log. Conferido em 22 arquivos reais
(393 camadas de pintura, 82.925 ladrilhos), comparando a composição com o `mergedimage.png` que o Krita grava:

| | Antes | Depois |
|---|---|---|
| Camadas de pintura que falhavam sem aviso | 330 de 393 (as outras 63 não têm ladrilho) | 0 |
| 8 bits (sRGB) sem vetor, erro médio por canal (0 a 255) | camadas vazias | 0,00 |
| 16 bits, erro médio | camadas vazias | mediana geral ~1 |

- **Também passou a ler:** cor de fundo da camada (`.defaultpixel`), perfil em luz linear, que é o padrão do Krita em
  16 bits (`io/icc_linear.*`, converte para sRGB), "herdar alfa" como camada de recorte, e a máscara no nome que o
  Krita usa (`.pixelselection`). A máscara não apareceu em nenhum arquivo real: **falta conferir com um**.
- **Diferenças que ficam:** o DRAW mistura transparência em sRGB e o Krita, nesses arquivos de 16 bits, em luz linear
  (sombras suaves saem mais escuras). Vetor, texto e estilo de camada ficam de fora, com aviso.
- **Só o canvas:** o que o Krita guarda fora da folha não entra (como no PSD).

**Avisos ao abrir `.kra` e `.psd` (2026-12-24).** `DrawLoadReport::damaged_items` lista o que estava ilegível, com o nome
da camada. O `.psd` passou a avisar também de camada de ajuste, de preenchimento e efeitos ligados
(`io/psd_layer_features.*`); camada sem nenhuma cor legível fica vazia, em vez de um retângulo preto opaco.
16 bits para 8 arredonda (`io/sample16.hpp`). Arquivo malformado: lados e posições dos ladrilhos e aninhamento do XML têm
teto (antes, leitura fora da memória e estouro de pilha). Rodado com AddressSanitizer e UBSan.

Testes: `KraReader`, `PsdReader`, `RecentFilesUi` [4] (os avisos na janela), `CoopResize` [5] (`.kra` → sala → pintar →
`.draw`). `tests/kra_fixture.hpp` monta o formato verdadeiro.

**Modos de mesclagem conferidos contra o Krita (2026-12-24).** 34 arquivos gerados pelo Krita 6.0.5
(um por modo, máscara e pastas), cada um comparado com todos os modos do DRAW. `luminize` abria como
Adição (erro médio 94) e é só o brilho, sem par aqui; `linear_dodge` caía em Normal (84) e é a Adição
(3,0; o resto é a opacidade antes do corte, como no SAI). A máscara de transparência bate em todos os
pixels. O que não tem par (modo, pasta com modo próprio, pasta isolada com modos dentro) passou a ser
avisado, também no `.psd` (`io/blend_notes`; o modo da pasta vem do bloco `lsct`). Gabarito gravado
pelo Krita na suíte: `tests/golden/krita_real.kra`. Testes: `KraReader` [6] e [7], `PsdReader`,
`RecentFilesUi` [4]. Gerar outros: `kritarunner -s <script>` com `QT_QPA_PLATFORM=offscreen`, sem
`DISPLAY`/`WAYLAND_DISPLAY`, dentro de `dbus-run-session`, e `HOME`/`XDG_*` numa pasta temporária.

## Pasta isolada e modo de mesclagem da pasta (2026-12-24)

`Layer::IsolatesContent()`: a pasta isolada é composta sozinha e só então misturada, com o modo e a
opacidade dela. Sem a marca a pasta é "passar através", como sempre foi, e o modo gravado nela não vale:
documento antigo abre idêntico.

- **Compositor** (`render/renderer_groups.cpp`): `CollectScopeRefs` monta a pilha pasta a pasta; a pasta
  isolada vira uma `TileRef` com `content` (as referências de dentro), composta em `BlendTileRef` só no
  trecho pedido. Compor o ladrilho inteiro na montagem custava 0,55 ms por toque de 48 px com 6 camadas na
  pasta; assim custa 0,05 ms (pasta comum: 0,013). Toque de 600 px: 1,0 ms contra 0,31. Com 15 camadas:
  0,10 e 2,1 ms. Folha de 2048², build de desenvolvimento, medianas de 60.
- **Opacidade**: `ResolveCompositeLayerState` para na primeira pasta isolada; `ResolveEffectiveLayerState`
  (cadeia inteira) continua para exportar camada e para saber se algo aparece.
- **Placa**: dentro da pasta a camada residente não vale; acima da camada riscada, a pasta entra como um
  passo com o modo dela.
- **Arquivos**: `.draw` num apêndice opcional (`DRAW_ISOLATED_1`, `io/draw_io_isolated.*`; build antigo abre
  como "passar através"); `.psd` lê e grava a chave da pasta; `.kra` lê `passthrough` e o modo. Os avisos de
  pasta ao abrir saíram; fica o de modo sem par.
- **Sala**: protocolo 13, a marca viaja nas flags da camada e muda com `kEditBlend`.
- **Conferido contra o Krita 6.0.5**: dez arquivos gerados (modos, opacidade, aninhadas, "passar
  através"), diferença máxima de 2 em 255. Nos três arquivos reais com
  pastas isoladas: `Ui_marvel_interface` foi de 4,20 para 3,84 de erro médio (o que sobra é vetor, texto e
  estilo); `launcher` (0,19) e `lucario` (0,67) não mudaram, a diferença deles é o recorte (ver ROADMAP).

Testes: `IsolatedFolder`, `IsolatedFolderUi`, `CoopBorder` [3], `KraReader`, `PsdReader`. Wine não rodado.

## Suíte no Wine (2026-12-24)

Todos os testes no Wine passam: 76 de 76 sem janela, e `GpuSurface` e `GpuResidentUi` de novo com janela.
Vale também para as entregas de dezembro abaixo que dizem "Wine não rodado".

- **Causa da maioria das falhas:** o Wine descarta as variáveis `QT_*` do Linux, então `QT_QPA_PLATFORM=offscreen`
  nunca valeu e a suíte abria janelas de verdade; foco e janelas por cima derrubavam testes ao acaso. O certo é
  `WINEQT_QPA_PLATFORM` (`build_windows_cross.sh` corrigido). Sem janela não há OpenGL no Windows: os testes
  da placa se pulam, por isso rodam uma segunda vez com `windows`.
- **Defeito do programa corrigido:** os textos da barra de status (memória, posição, pressão) entravam na largura mínima
  da janela. Em janela pequena ela crescia no meio do traço e o canvas andava sob a caneta
  (`window_layout_builder.cpp`).
- **Só nos testes:** `move_bench_probe` não compilava no Windows; pontos e larguras fixos que as fontes do Wine
  mudavam (`CoopE2EUi`, `WorkspaceProfilesUi`, `BrushUi`, `ShapeUi`); o tique do alcance contado como ponto
  (`StrokeQueueUi`).
- **Limites:** no Wine, a queda de um convidado no meio do envio do documento às vezes não é avisada; ele sai pelo
  prazo sem atividade (120 s). Não conferido em Windows de verdade. `GpuResidentUi` com janela falhou uma vez nas
  três cópias ao mesmo tempo, na vista girada; não se repetiu em 24 execuções e a causa não foi achada.

## F55 — Degradê com várias cores e presets (2026-12-24)

- **Motor** (`core/effects/gradient_ramp.*`): 2 a 16 paradas, cada uma com posição, opacidade e cor (própria,
  principal ou secundária). Duas na mesma posição = troca seca. `GradientTool::Apply` recebe a rampa.
- **Gate:** o degradê de duas cores tem os pixels de antes, byte a byte (o teste carrega a fórmula antiga).
- **Translúcido:** com alguma parada translúcida, o degradê entra por cima da pintura (também na máscara e com
  a transparência travada); com todas opacas, troca o que havia, como antes.
- **Editor** (`ui/color/gradient_editor.*`, `gradient_bar.*`) nas Propriedades [Gradiente]. Sete de fábrica, até
  64 da pessoa.
- **Arquivo** (`io/gradient_io.*`): bloco versionado com CRC no fim do `settings.bin` (em uso + presets) e no fim
  do `.drawbrushes` exportado. Versões anteriores ignoram o bloco nos dois. Importar não repete um degradê
  igual e numera nome repetido.
- **Dithering ficou de fora:** mudaria os pixels do degradê de sempre.
- **Linear ou radial** no painel (2026-12-24): o radial sai de onde o arraste começa, e um círculo mostra até onde
  vai. A escolha é da ferramenta, não do preset; é um byte no fim do bloco (sem ele, linear).
- **Limite:** exportar o pacote ainda pede ao menos um pincel personalizado.
- Testes `Gradient` (conjunto `ToolsUi`) e `GradientUi`. Conferido na janela real (offscreen) e no Wine.

## F54 — Formas: linha, retângulo e elipse (2026-12-24)

Ferramenta nova na barra da esquerda (`ToolId::Shape`, categoria própria; atalho em Preferências, sem tecla de
fábrica). Arrastar mostra a prévia na espessura e na cor do pincel; soltar desenha.

- **Pincel:** o último usado (ferramenta ou preset); borracha não conta, porque o E liga e desliga no meio do
  trabalho. Os controles do painel são os desse pincel, e mexer neles vale para ele. O layout guarda o preset;
  sem preset, ao reabrir o programa ela começa com a Caneta. Forma e preenchimento escolhidos valem até fechar.
- **Contorno pelo motor (I8):** `CanvasStrokeHandler::DrawPath`, tirado da reta com Shift, que passou a usá-lo.
  Pressão cheia, sem estabilizador; simetria, máscara, seleção e placa como na reta. Na sala vai como traço.
- **Preenchimento:** o da forma à mão do balde (`BucketTool::FillShape`), por baixo do contorno, no mesmo passo de
  desfazer; só ele = cor principal, junto do contorno = secundária. Na sala vai em ladrilhos, um gesto só.
- **Cantos:** a curva do motor passava ~0,3 px do canto. Os últimos passos de cada lado caem pela metade
  (`AppendSideIntoCorner`). A forma automática passou a fazer o mesmo em 2026-12-30.
- Teste `ShapeUi`. Conferido na janela real (offscreen) e no Wine. Testado à mão em 2026-12-24.

## F42e/F42f — Exportar num diálogo só (2026-12-24)

Formato (PNG, JPEG, BMP, PSD), qualidade do JPEG, fundo transparente, tamanho (porcentagem, largura e altura
ligadas), DPI, imagem inteira ou camada por camada, nome e pasta numa janela, com prévia (xadrez quando o fundo
sai transparente) e a lista do que vai gravar. Só aparece o que vale para o formato.

- **Motor** `io/export_job` (`RunExportJob`): só lê, roda no `QThreadPool` sobre um `ShareCanvasSnapshot` tirado
  quando o diálogo abre, então pintura que chega da sala não entra pela metade. Cancelar vale entre arquivos
  e antes de gravar o atual; a gravação em si não é interrompida. Falha num arquivo não para os outros.
- **Arquivo inteiro ou nada**: o codificador do Qt passou a gravar por `QSaveFile` (vale para toda exportação
  de imagem). O PSD usa a escrita atômica do `PsdWriter`.
- **Redimensionar** (`io/image_scale`): cúbica pré-multiplicada, com janela proporcional ao reduzir; a memória
  extra são algumas linhas por thread. 4000² → 2000²: 10 ms; → 6000²: 32 ms (build de desenvolvimento). A
  primeira versão clareava a cor junto da borda por cortar o alfa antes da divisão; o teste [6] pegou.
- **PSD**: no tamanho e DPI do documento, com o aviso de compatibilidade de sempre.
- **Lembrado**: escala, qualidade e pasta num anexo novo no fim do `settings.bin` (`DRAWEXPX`); o antigo não
  mudou de tamanho, e um build anterior continua achando os favoritos depois dele.
- `ExportLayersToFolder` saiu: um caminho só de gravação. Teste `ExportUi` [5] a [9]. Conferido na janela real
  (offscreen) com um `.kra` de 16 camadas visíveis. Wine não rodado.

## F42c — Exportar PDF (2027-01-02)

- `io/pdf_writer` (C++ puro, zlib que já existia): uma imagem por página, RGB de 8 bits sem perda, comprimida linha a linha
  direto no arquivo, com os filtros do PNG. Sem camadas, sem transparência (sai sobre o papel) e sem perfil de cor.
- Página do tamanho do desenho (pela resolução) ou A5, A4, A3 e Carta, deitada ou em pé como ele; margem de 0 a 50 mm
  (`io/pdf_page`). "Camada por camada" vira uma página por camada num arquivo só, de baixo para cima.
- A escolha fica num anexo novo no fim do `settings.bin` (`user_settings_export_document_io`), junto com os 16 bits do PSD.
- Conferido fora: no Ghostscript a 72 DPI e na imagem extraída pelo poppler, diferença 0 no desenho de prova e na Sumi de
  Natal (1597 x 1080: 1,1 MB com duas páginas).
- G7: `io` sobe 1, e é o texto da versão do formato ("%PDF-1.6"), não um número da conta.
- Testes: `PdfWriter` (índice, pixels, vírgula do idioma do sistema, página gigante, cancelar) e `ExportUi`.

## Onze modos de mesclagem (2026-12-24)

Saturação, Luminância (a "Luminosidade" do Krita e do Photoshop; aqui esse nome já era da Adição), Cor mais
escura, Cor mais clara, Exclusão, Luz brilhante, Luz do pino, Mistura sólida, Subtrair, Dividir e Dissolver.
Valem em camada e em pasta isolada, na sala (protocolo 13), no `.draw`, lendo `.kra` e lendo e gravando `.psd`.
Build antigo abre o `.draw` com esses modos como Normal.

- **Contas** em `core/effects/blend_pixel_math.hpp` (cor e canal, sem opacidade) e `blend_modes.hpp`
  (composição). SSE2: `blend_row_contrast.cpp` (canal a canal) e `blend_row_recolor.cpp` (cor inteira); a
  máquina comum saiu para `blend_row_composite.hpp`. Placa: `gpu_stack_shader.hpp`.
- **Dissolver** é sorteio: `DissolveLevel` sai da posição no ladrilho, então o desenho dos pontos é o mesmo
  ao recompor, na placa e em outra máquina, e se repete a cada 256 px. O Krita sorteia outros pontos: só a
  proporção é comparável. Mesclar para baixo e o conta-gotas usam `BlendAt`, que recebe a posição.
- **Contra o Krita 6.0.5**, um arquivo por modo em três situações (opaco, translúcido com opacidade, sobre
  fundo translúcido): diferença máxima de 1, 1 e 3. Gabarito na suíte: `tests/golden/krita_modes.kra`.
- **Placa contra processador** (`GpuResidentUi`, teste 7, todos os modos): máxima de 2.
- **Matiz e Cor sobre fundo translúcido** (corrigidos no mesmo dia, decidido com o usuário): a cor nova valia
  até onde o fundo não cobre. Agora os dois passam por `WhereCovered`, como os novos. Contra o Krita, em pasta
  isolada translúcida: Matiz, erro médio 20,0 → 0,5; Cor, 15,6 → 1,6. Sobre fundo opaco nada muda (8 milhões
  de pares sorteados, bit a bit).
- **Cor, conta nova** (mesmo dia, decidido com o usuário; esta muda também sobre fundo opaco): o canal que
  estourava era cortado, e o brilho se perdia. Agora é `WithSatAndLuma` com a matiz e a saturação da camada,
  como no Krita. Erro médio e máximo: opaco 2,9 / 42 → 0 / 0; translúcido 1,1 / 16 → 0,2 / 1; pasta isolada
  1,6 / 36 → 0,4 / 2. Onde nada estoura muda no máximo 1 nível (antes truncava, agora arredonda).
- Continuam sem par, com aviso: Apagar, Atrás, a Mistura sólida própria do Krita e os modos só dele.

Testes: `BlendRowModes` (rápido = referência em todo par de canais e de alfas; [9] Dissolver), `KraReader` [9],
`PsdReader`, `PsdWriter` (toda chave vai e volta), `IsolatedFolderUi`. Wine não rodado.

## Conjunto de recorte: a base manda na transparência (2026-12-24)

A base e as recortadas por cima dela são um conjunto (`render/renderer_clip.cpp`, `TileRef::clipped`): as
recortadas pintam sobre a base como se ela fosse opaca, e o resultado entra na pilha com a cobertura da
base (alfa, opacidade e máscara dela). Antes cada recortada somava transparência, e a opacidade e a máscara
da camada-base não contavam. Onde a base é opaca a imagem é a mesma; onde é translúcida, documentos com
recorte mudam (decidido com o usuário).

- **Fora do conjunto** (só o alfa da pintura da base, como antes): base oculta, camada-base com contorno,
  recortada com contorno e as de cima dela, base de outra pasta, e composição parcial sem a base inteira.
- Pasta **acima** da recortada (agrupar camadas não vizinhas) não serve de base.
- **Placa**: mesma conta em `gpu_stack_shader.hpp`; a textura `clip_base` leva a base, `below` para antes dela.
- **Contra o Krita 6.0.5**: os doze arquivos de recorte, com base opaca ou translúcida, têm diferença
  máxima de 1 (antes, até 51). Erro médio nos reais: `launcher` 0,07 → 0,03 (máxima 1), `desein 2`
  1,64 → 1,06, `temp` 1,73 → 1,37, `aaaa` 0,90 → 0,72. Os três `banner` e o `modelo` subiram 0,01 a 0,03: o que
  falta neles é estilo de camada e vetor.
- **Custo**, folha de 2048², base translúcida em toda parte: camada-base, toque de 48 px 0,009 → 0,026 ms, de
  600 px 0,21 → 0,78; pasta-base com 6 camadas, 600 px 0,99 → 1,31. `ScratchTile` evita alocar e zerar ladrilho.

Testes: `ClipToFolder` [5] e [6], `LayerSandwich`, `GpuResidentUi` (dois casos novos no Teste 7). Wine não rodado.

## Recorte pela pasta inteira (2026-12-24)

A base do recorte é a primeira camada não recortada abaixo, **na mesma pasta**; se o que está abaixo é uma
pasta com camadas, é o conjunto dela (`FindClippingBaseLayer`, `ClipToFolder`, `TileRef::clip_content`,
composto só no trecho, como a pasta isolada). Antes valia só a camada de cima da pasta. Muda a imagem de
documento que já tinha recorte logo acima de pasta. Pasta sem camada não serve de base; pasta oculta esconde
a recortada.

- **`.kra`**: "herdar alfa" recorta por tudo o que está abaixo no grupo. Com mais de uma camada abaixo, o
  leitor as põe numa pasta comum, "Base do recorte" (`GatherClippingBase`), que não muda a imagem. É o caso
  comum: 12 vezes nos 21 arquivos reais, contra 1 de pasta.
- **Placa**: a camada recortada por pasta pode ser residente; riscar dentro da pasta que serve de base, não.
- **Contra o Krita 6.0.5**, bases opacas: diferença máxima de 1 (só não com a pasta-base translúcida, ver
  ROADMAP). Erro médio nos reais: `lucario` 0,67 → 0,31 (o resto é luz linear), `launcher` 0,19 → 0,07,
  `desein 2` 1,83 → 1,64, `war` 1,12 → 1,08, `Ui_marvel_interface` 3,84 → 3,78.
- **Custo** com 6 camadas na base, folha de 2048²: toque de 48 px 0,010 → 0,042 ms; de 600 px 0,20 → 0,90 ms.

Testes: `ClipToFolder`, `KraReader` [8] (`tests/golden/krita_clip.kra`). Wine não rodado.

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

## Polimento do que já existia (2026-12-24)

- **Óleo Real (processador)**: mistura de pigmento em SSE2 sem mudar um pixel (md5 do `--dump-canvas`
  igual em 4 cenários). Medianas intercaladas, Ryzen 9 7900, Release: `sweep_oil_real` 1363 → 1238 ms (−9%),
  `sweep_oil_real_mid_tex` 649 → 571 (−12%), `oil_real_large` 69,9 → 59,5 (−15%), `oil_real` 27,4 → 26,3 (perto
  do ruído). Lição: gravar em faixas que se sobrepõem custava 43% do carimbo (leitura à espera da escrita).
- **Quadro de referências guardado (F41a)**: `ReferenceBoardStore`, em `<AppData>/references/` (`board.json` e um
  PNG por imagem). Imagem que não abre é pulada e o arquivo dela não é tocado.
- **Conta-gotas único (F41b)**: a ferramenta, a tecla temporária e "Pegar cor" do quadro são o mesmo modo.
  Arrastar mostra a cor ao vivo e escolhe ao soltar. Teste `ReferenceEyedropperUi`.
- **Máscara de pasta (F25)**: na pasta comum vale por camada, como a opacidade dela; na isolada ou com contorno,
  no conjunto (a borda segue o que sobrou). Vai em `.draw`, `.psd` e na sala; vem do `.kra`. Protocolo 14. A prévia do
  Ctrl+T não mostra o que a máscara da camada esconde. Teste `FolderMask`.
- **Linework (F8)**: borracha por trecho (opção na ferramenta), Mover, setas e Ctrl+T agem nos nós
  (`linework_mapping`); a espessura segue a escala. Vale junto com raster numa pasta. Na sala, um gesto em N traços
  é difundido uma vez só (`more_follow`). Com seleção, vai inteiro o traço que tem nó dentro dela. Na distorção
  em perspectiva a prévia é a imagem esticada; a curva final sai dos nós e pode diferir um pouco.
- **Lista de camadas**: refazer as linhas (ocultar, recolher pasta) não rola mais até a camada ativa
  (`layer_list_scroll.hpp`); só vai até ela se mudou ou já estava à vista. Teste `LayerListScroll`.
- **Lupa do conta-gotas**: `EyedropperLoupe` (desenho) e `CanvasEyedropperHandler` (gesto), no canvas e no quadro de
  referências. A ferramenta passou a fazer o gesto da tecla temporária: escolhe ao soltar, não ao apertar. Teste
  `EyedropperLoupeUi`.
- **Formas (F54)**: retângulo arredondado, triângulo, losango, polígono e estrela (3 a 24 lados ou pontas), seta e
  coração.

## F60 — Quadro de referências estilo PureRef (2026-12-14)

`ui/dialogs/reference_board`: itens com imagem, centro, escala e giro próprios. Abrir vários
arquivos, colar e arrastar (PNG/JPG/BMP/WebP/GIF, e a imagem achatada de `.kra` e `.ora`).
Arrastar o fundo move o quadro; roda dá zoom no cursor; **Ajustar** e **100%**; Ctrl+roda muda o
tamanho da imagem, Ctrl+Shift+roda gira; **Pegar cor** e Alt+clique. Sem atalho de teclado novo. O
menu Visualização chama **Referências**. Teste `ReferenceImage`.

**Arrastar (2026-12-24).** A imagem solta entra com o centro no ponteiro (antes, sempre no lugar padrão). Quando o
programa de origem anuncia uma imagem e a manda vazia, valem os arquivos que vieram junto; antes nada acontecia.
Teste: `ReferenceImage` (7), com os eventos de arrastar.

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

## Testado à mão (2026-12-24)

Testado por SrShadowy usando o programa, além dos testes automáticos:

- [x] Máscara de camada, segunda versão, e máscara de pasta (F25)
- [x] Linework: borracha por trecho, mover e Ctrl+T (F8)
- [x] Conta-gotas único, com lupa, e quadro de referências guardado (F41a, F41b)
- [x] Pincel pela placa de vídeo (F64)
- [x] Tela acompanhando o pincel gigante
- [x] Dica de cor e lupa do seletor (F43)
- [x] Ctrl+Alt + arrastar para ajustar o pincel, no KDE/Wayland (F36c)
- [x] `[` e `]` no teclado ABNT2 (F36b)
- [x] Formas e degradê (F54, F55)
- [x] Quadro de referências com muitas imagens (F60)

Pelos testadores, no Windows (2026-12-29):

- [x] Caneta com o Windows Ink ligado, sem riscos da mão (F45)
- [x] Pressão com o Windows Ink desligado (WinTab, F59)
- [x] Botões da caneta (F48)
- [x] Cursor ao trocar de painel (F45)
- [x] Simetria na sala, entre Linux e Windows (F41f)

Por SrShadowy (2026-12-29):

- [x] Expulsar e banir numa sala: o expulso consegue voltar, o banido não (F66)
- [x] Sala online longa entre duas internets: horas desenhando no canvas de outra pessoa (F66)
- [x] Pasta dentro de pasta na sala: ocultar e mostrar (F38)

Placa NVIDIA e o resto da sala entre duas máquinas continuam no [`ROADMAP.md`](ROADMAP.md).

## Interface em inglês, primeira parte (2026-12-24)
- Sistema de tradução do Qt: o texto em português no código é a chave, `draw_en.ts` é a lista e
  `draw_en.qm` vai embutido no programa. Os dois ficam no git, então compilar não exige o Linguist.
- Feito: as 16 telas do Designer, os menus da janela, o menu da sala, o do clique direito no canvas e
  os textos do próprio diálogo de Preferências. O resto aparece em português (lista no ROADMAP).
- Idioma em Preferências → Geral, num anexo do `settings.bin` (só existe depois de escolher). Vale ao
  reabrir. **Decisão:** sem escolha = português; seguir o sistema mostraria uma interface misturada.
- "Restaurar padrões" mantém o idioma.
- Segunda parte, no mesmo dia: barra de cima, painéis de ferramenta, pincel, cor, camadas e
  histórico (menos os nomes dos passos), editor de pincel, barra da seleção e janela flutuante.
- **Decisão:** texto que vira dado (nome do pincel, da categoria no histórico e na sala) fica em
  português no dado e só é traduzido ao mostrar: numa sala, dois idiomas veem o mesmo documento. O
  motor marca com `DRAW_UI_TEXT` (sem Qt) e a interface traduz com `UiText::FromEngine`.
- Pincel do usuário nunca é traduzido, mesmo com nome igual ao de um de fábrica (`BrushDisplayName`).
- Terceira parte, no mesmo dia: o que faltava. Preferências inteiras, diálogos, importar e exportar,
  avisos de arquivo (`src/io`), sala (`src/net`, contexto `Coop`), avisos sobre o canvas, HUD e passos
  do histórico (em português no dado, traduzidos na lista).
- **Decisão:** nome novo no documento ("Camada 1", "Grupo 2", "(Cópia)", "Sem título") nasce no idioma
  de quem criou e depois não muda. O motor traduz com `TranslateUiText`, que chama a função que a
  interface instala; sem interface, sai em português.
- **Decisão:** sem escolha, vale o idioma do sistema (`ResolveUiLanguage`): português se o sistema
  estiver em português, senão inglês. O "beta" saiu da lista.
- As comparações com texto de tela ("Sem título", "Vai gravar") viraram `IsUntitledTitle` e um campo.
- O aviso da sala dizia que balde, gradiente, transformar, filtros e colar ficavam bloqueados: já
  sincronizam. Agora os dois textos dizem o mesmo, e só recortar o canvas fica de fora.
- O teste `UiTranslation` passou a acusar também texto em português sem acento e cobre Preferências,
  exportar, novo canvas, sala, sobre, logs, referências e a lista do histórico.

## Arquivos que pedem memória demais (2026-12-25)

Relatório do usuário (PSD), estendido aos outros leitores. Um arquivo de dezenas de bytes derrubava a abertura.
- PSD: a tabela de linhas RLE é conferida contra o arquivo (camada e imagem achatada), lados e canais têm o teto do
  formato, cantos em 64 bits, e canal que o DRAW não usa não é descomprimido.
- `io/solid_fill`: a folha de uma cor só divide até quatro ladrilhos. 20 máscaras em 30000 px: 41 MB, eram ~73 GB.
- `Tile` lança `std::bad_alloc` sem memória (antes ficava sem pixels e a escrita caía no endereço zero);
  `FileManager::OpenDocument` devolve `OutOfMemory`. Reserva de ladrilhos: 1,56 us antes e depois.
- BMP/PPM internos conferem o tamanho (na janela quem lê é o Qt).
- 53 `.kra` reais: mesmos pixels antes e depois. Testes: `HostileFiles`, `KraReader` [5].
- Aberto: um arquivo coerente e muito comprimido ainda pode pedir o que a folha dele pede (até ~7 GB numa camada).

## Camadas: ladrilho branco ao riscar e soltar entre pastas (2026-12-25)

Achados pelo usuário desenhando.
- **Ladrilho sem parte da pintura durante o traço pela placa**: camada recortada por uma pasta que tem outro recorte
  dentro. `ComposeSandwichClipBase` tomava o conjunto de dentro pelo da camada e largava o resto da pasta. Só a tela:
  os pixels e o arquivo estavam certos. No desenho dele, 7 de 16 ladrilhos errados; agora 0. Testes: `LayerSandwich` 3
  e `GpuResidentUi` 7.
- **Soltar entre duas pastas** (`ui/layers/layer_drop_target`): só 4 px no topo da pasta de baixo deixavam a camada fora
  das duas. Agora o quarto de baixo da última linha da pasta (ou da pasta recolhida) e o quarto de cima da seguinte
  caem fora; o recuo da marca mostra o nível, e entrar na pasta contorna a linha dela.
- **Mover pasta** (`core/layers/layer_arrangement`): ela pulava posições a mais (uma por camada de dentro) e largava o
  que estava em subpasta. O desfazer guarda a pilha inteira: devolve o lugar e a pasta, num passo só. Teste: `LayerDrop`.

## Mesclar abaixo com recorte (2026-12-25)

Achado pelo usuário: mesclar uma camada recortada na de baixo trazia de volta a tinta que o recorte escondia.
- `BlendLayerTileDown` ignorava o recorte. Agora pinta como o compositor: sobre a base como se fosse opaca, com a
  transparência dela no resultado. Na sala é a mesma função, no anfitrião.
- O histórico guardava a posição no lugar do id: desfazer só funcionava quando os dois batiam, e refazer mexia nas
  cópias guardadas. Agora guarda o id e devolve cópias.
- Pasta (em cima ou embaixo) e Linework embaixo eram aceitos: a tinta sumia, ou a pasta soltava o que tinha dentro.
  Agora são recusados. Testes: `LayerMerge` e `CoopLayerSession`.
- A opacidade e a cor da camada de baixo passavam a valer também para a de cima (84% sobre 32% virava tudo 32%).
  `BakeLayerLook` as grava nos pixels antes, e a camada que sobra fica em 100%. Na sala, o anfitrião manda então
  todos os ladrilhos da de baixo.

## Motivo da queda no log (2026-12-26)

Dois logs de Windows (RTX 5060) paravam no meio de um traço de 5000 px pela placa em folha 9999², sem dizer nada.
- `InstallCrashLog` (`core/base/crash_log`) registra exceção não tratada, abort e, no Windows, falha de acesso, com
  a pilha já com os nomes das funções, thread, registradores, memória e módulos. Grava direto no arquivo, sem o
  `Logger`, do mais seguro para o mais arriscado. A queda segue o caminho de antes.
- Os nomes vêm da tabela de símbolos que o MinGW deixa no `.exe` e nas DLLs do Qt (`crash_symbols_windows`).
- Conferido no Wine com um executável de teste: acesso inválido (também em outra thread), `bad_alloc` (também dentro
  de laço OpenMP) e abort. Teste: `CrashLog`.
- **Pilha esgotada em thread de segundo plano (2026-12-28):** ficava sem registro, porque só a thread da interface tem
  pilha reservada para chegar ao último tratador. Agora sai no primeiro aviso, como a corrupção de memória. Achado
  pelo `CrashLog` na suíte do Wine da 0.2.27.
- **A causa (2026-12-27)**: o registro de uma terceira queda igual mostrou heap corrompido numa thread de segundo
  plano que terminava (`tls_callback` → `free`). O MinGW 13.1 do kit do Qt emula `thread_local` e libera a
  memória da variável antes do destrutor dela; um `std::vector` `thread_local` então libera um endereço lixo. O
  OpenMP encerra threads quando a equipe diminui, o que acontece no meio do traço. Não era o driver.
- Reproduzido no Wine com clang `-femulated-tls` e o `__mingw_cxa_thread_atexit`: 800 liberações inválidas em 800
  threads; com `ThreadScratch` (`core/base/thread_scratch`), zero. Linux e o pacote cruzado (GCC 16, TLS nativo) não
  têm o defeito. Trocados: mistura do óleo (`smudge_mix`), `ScratchTile` e `ReduceTile`. Teste: `ThreadScratch`.

## Salvamento, recortar, fechar e autosave (2026-12-27)

Seis erros achados numa leitura do código, cada um reproduzido antes da correção:

- **Salvar podia responder "salvou" sem ter salvado** (`io/atomic_file.cpp`): com o destino recusando a
  troca (no Windows, arquivo aberto por outro programa ou somente leitura), a cópia de reserva falhava,
  o erro era apagado pela remoção do temporário e o autosave ia embora junto. Agora `Commit` devolve
  erro, o documento continua modificado, o autosave fica e a janela explica antes de pedir outro lugar.
  Disco que recusa os dados no `fsync` também é erro; no Windows o `_commit` nunca funcionava (arquivo
  aberto só para ler). Teste: `IOFormats` (teste 3); os três casos do Windows conferidos no Wine.
- **Recortar ignorava a camada travada e apagava o desenho ao pintar na máscara**: recortar uma área
  agora é copiar + o mesmo apagar do Delete (`ClearSelectedArea`), dentro e fora da sala; sem seleção,
  camada travada não sai. Teste 11 de `LayerClipboard`.
- **Copiar e fechar podia derrubar o processo na saída**: a camada copiada (estática) era devolvida à
  reserva de ladrilhos já destruída. A reserva não é mais destruída. Teste: `ClipboardExit`.
- **Duas janelas do DRAW dividiam o autosave**: cada janela tem a sua vaga (`ui/document/autosave_slot.*`:
  pasta, diário e trava). A primeira usa os nomes de sempre; quem abre recupera também as vagas de
  janelas que caíram.
- **Fechar uma aba deixava autosave velho das outras**: o autosave usa a identidade do documento
  (`DocInfo::autosave_key`), não a posição da aba; o `.bak` do snapshot sai junto. Testes 9 e 10 de
  `AutosaveAsync`.

## Fechar com a vista pela placa (2026-12-26)

Ao sair, o contexto da placa era apagado antes da vista, que ainda o usava para devolver as texturas (memória já
liberada: passava por sorte). `GpuState` agora sai por `qAddPostRoutine`, registrada depois da do contexto, e as
rotinas rodam da última para a primeira. As entradas `<Nome>.Gpu` rodam com `MALLOC_PERTURB_`, que derruba o teste
nesse caso (`GpuView` caía no código antigo).

## Clique direito no canvas e vista virada (2026-12-28/29)
- O clique direito abre um menu em semicírculo em volta do cursor, virado para onde há espaço no canvas:
  girar e espelhar a vista, voltar ao normal e trocar entre a ferramenta e a borracha. Mexe só na vista;
  girar o desenho fica no menu Imagem.
- Os botões 0° e Espelho da barra acendem com a vista virada, e clicar neles desfaz.
- Vista espelhada ou em ângulo reto: desenhada em pé e virada por cópia exata. Quadro de 2560×1440 a 100%,
  no processador (mediana, máquina em uso): 90° de 9,6 para 4,8 ms, 180° de 5,4 para 2,8, espelhada de 5,3
  para 2,5. Ângulos quebrados e tela a 125% ou 150% seguem no caminho de antes. Teste `RightAngleView`.

## Roda de cores em cinza na máscara (2026-12-29)

Com a máscara de camada ou de pasta como alvo de pintura, a roda de cores vira um seletor de tons de
cinza (`ColorWheelWidget::SetGrayscale`): nos quatro formatos o valor vem da altura (quadrado/anéis
topo branco, base preta; triângulo e esfera também pelo valor; a barra lateral do quadrado vira
valor), a imagem e as amostras ficam neutras e a escolha devolve cinza puro. O indicador acompanha o
valor. Os atalhos de brilho partem do tom à vista, e os de matiz e saturação não fazem nada ali. Sair do
alvo devolve os formatos coloridos e as cores que estavam antes, também ao fechar o programa com a
máscara como alvo. Testes: `ColorWheelShapes` [13] e [14], e `LayerMaskUi` [13] (todos os formatos e o
caminho real pincel → máscara).

## Ctrl+Z do convidado antes da confirmação (F14, 2026-12-29)

Visto por SrShadowy numa sala com atraso alto. A fila do convidado só tinha os gestos que o anfitrião já
tinha confirmado, então o `Ctrl+Z` logo depois de pintar tirava o traço **anterior**; no mesmo ladrilho ele
era recusado e o passo do anterior se perdia; o `Ctrl+Y` logo depois do `Ctrl+Z` era ignorado.

- Cada tecla escolhe o gesto na hora, confirmado ou a caminho, e o pedido espera por ele
  (`CoopHistoryRequests`, `coop_replica_history.cpp`). O protocolo não mudou.
- `Ctrl+Z` e `Ctrl+Y` que ainda não saíram se anulam; o painel de histórico já mostra os que esperam.
- Recusado por um gesto próprio mais novo, o passo volta à fila; por causa de outra pessoa, sai dela.
- Commit vazio ou descartado não deixa mais um pedido à espera, e o traço de Linework não ganha passo.
- `RequestUndo`/`RequestRedo` devolvem se havia o que desfazer; a interface não pergunta antes.
- Conferido em fio simulado com 200 ms por sentido: some o traço certo nos dois casos. O `CoopResume` mudou de
  expectativa: fora do ar, o `Ctrl+Z` tira o último traço, não o de antes da queda.

---

## Balde, mover e filtros como diferença na sala (F14, protocolo 18, 2027-01-02)

Só o traço ia como diferença; o resto mandava cada ladrilho inteiro, do convidado ao anfitrião e dele aos outros.

- Nos dois sentidos vai a **menor** das duas formas, comparadas já compactadas (`EncodeSmallestPixels`). Aproveitar
  a regra do traço (diferença quando muda menos da metade) pioraria: mover a camada inteira pesaria ~50% a mais. O
  desfazer e o refazer, que usavam essa regra, passaram para a nova. O traço continua na dele.
- O convidado só manda diferença quando o retrato de antes é com certeza o do anfitrião (`CoopReplica::DeltaBase`):
  nada dele a caminho no ladrilho, nenhum desfazer sem resposta e o CRC do último commit batendo. Senão vai inteiro.
- O anfitrião confere o CRC antes de mexer no desenho. Com traço aberto por cima, a base é o retrato de antes dele.
  Se nenhuma fecha, recusa e manda o ladrilho certo (`ResolveDeltaDiff`).
- Medido nas camadas da Sumi de Natal, inteiro → agora: balde de 180 px em geral 2 a 5 vezes menos; brilho 1,3 a 6
  vezes; mover seleção de 1 a 7; desfoque 0 a 24%; mover a camada inteira, nada. Balde sobre textura (`CoopCommitDiff`):
  281 KB → 9 KB.
- Compactar 205 ladrilhos no convidado: 41 → 12 ms, mesmo comparando as duas formas (agora em vários núcleos).
- Testes: cinco casos novos no `CoopCommitDiff`; `NetEditProtocol` com a forma nova. Não medido: sala pela internet, Wine.

## Mover camada e pasta como comando na sala (F14, protocolo 18, 2027-01-02)

Mover muda quase todo pixel e a diferença não ajudava. Agora vai só "estes planos andaram dx, dy", e cada um
desloca o conteúdo **oficial** que já tem, com a mesma conta (`coop_move.hpp`).

- Um gesto é uma mensagem só (`MOVE_SUBMIT`), com todas as camadas e máscaras de dentro da pasta, e um `Ctrl+Z` só.
  O anfitrião responde com um `COMMIT` por plano, sem ladrilhos. Vale também para as setas seguidas e para quem
  move com tinta ainda a caminho: a conta parte sempre do oficial, não da prévia.
- O `COMMIT` leva o CRC do resultado. Não fechou (uma ferramenta aberta deixou o plano diferente do oficial): nada
  muda ali e quem recebeu pede o plano de novo.
- Cai nos ladrilhos, como antes: traço aberto de alguém no plano, ou commit de outro no meio do arraste.
- Desfazer e refazer também vão por comando quando nada saiu da folha, e aí o anfitrião não guarda os pixels de
  antes. Com desenho perdido na borda, ou tinta nova de outra pessoa fora dos ladrilhos do mover, vão pelos ladrilhos.
- Fila de quem está lento ou caiu: um ladrilho de antes de um mover não é mais descartado por outro de depois dele.
- A tela recompõe uma vez por repintura, e não uma por camada, quando a pasta de outro anda.
- Peso: o pedido de uma pasta de 40 camadas tem 174 B e cada `COMMIT`, 52 B de quadro. Antes, uma camada de 30
  ladrilhos pesava 307 KB, e isso para cada participante.
- Traços de Linework seguem pelo caminho deles. Ctrl+T também.
- Teste: `CoopMoveCommand` (pasta, borda, a caminho, tinta de outro, arraste junto, entrada no meio, queda,
  permissão e mensagem inválida) e o `CoopEditUi` com pasta dentro de pasta. Não medido: sala pela internet, Wine.

## Tela inicial nas preferências (2026-12-29)

Nova aba **Preferências → Tela inicial** com a pergunta "O que abrir na próxima inicialização?" e
quatro escolhas, guardadas no apêndice `DRAWSTRT` do `settings.bin` (padrão: canvas padrão):

- **Nada**: a janela abre sem documento, com um aviso no lugar do canvas; as ações de documento ficam
  desligadas e Novo/Abrir/Importar continuam funcionando para criar o primeiro documento.
- **Opções de novo canvas**: abre o diálogo de Novo Canvas; cancelar cai no canvas padrão.
- **O canvas padrão**: um canvas em branco 1920×1080 a 300 DPI, como antes.
- **O último trabalho**: abre o desenho mais recente de "Abrir recente" que ainda existe (uma imagem só
  se não houver desenho, porque a lista também guarda as importadas); sem nada, cai no canvas padrão.

Aberto com um arquivo (duplo clique), vale só o arquivo.

O `StartMain` agora aceita começar sem documento (nenhum canvas, painel de camadas vazio, ações de
documento desligadas) e liga o canvas na primeira aba aberta. Testes: `UserSettings` (round-trip e
padrão do anexo) e `WorkspaceProfilesUi` [9] (os cinco caminhos, incluindo o diálogo aceito,
cancelado, arquivo existente e sumido, "nada" → abrir canvas padrão e o OK da aba nova).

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
  `DRAW_STROKE_QUEUE=0` desliga por cima. Em sala, desde 2026-12-31 (abaixo).

| Cenário | Janela presa pelos eventos | Traço pronto em | Repinturas | Maior intervalo sem repintura |
|---|---|---|---|---|
| Óleo Real 5000 px, 8 eventos | 2370–2425 ms → 43–48 ms | 2370–2425 → 2338–2551 ms | 38 → 47 | 77–84 → 75–83 ms |
| Óleo Real 600 px, 80 eventos | 1649–1880 ms → 14–31 ms | 1649–1880 → 1736–1795 ms | 45–51 → 76–80 | 38–41 → 37–38 ms |

Teste `StrokeQueueUi` (7 casos; peças em `tests/stroke_queue_fixture.hpp`). Não coberto:
`QTabletEvent`, sala, relógio do airbrush parado com fila.

### Forma automática com pincel gigante em fatias (2026-12-30)

O redesenho da forma era um traço inteiro pintado dentro do soltar: a tela acompanhava, mas a janela não
atendia nada até o fim. Agora (`ui/canvas/canvas_auto_shape_redraw.*`) ele passa de 12 ms e continua por
um temporizador, com a janela livre entre as fatias.
- **Mesmos pixels e mesmo histórico:** pontos, ordem e relógio não mudaram. O passo "Forma Automática" só
  entra com a forma pronta; se alguém agir antes, ela termina primeiro.
- **O que não espera:** roda, arrastar a vista (botão do meio, Espaço, ferramenta Mão) e segurar Shift,
  Ctrl ou Alt. O resto termina a forma antes de ser atendido, como na fila do traço pesado.
- **Mesma opção da fila** nas Preferências; desligada, pinta de uma vez. Em sala, em fatias desde 2026-12-31.
- **Medido** (Óleo Real 5000 px, 3840×2160, reta de 60% da folha, Debug, sem placa): o soltar prende a
  janela por 1065–1137 ms → 140–151 ms. A forma inteira leva o mesmo (1065–1137 → 1074–1208 ms). No meio, a
  maior espera foi de 262 a 350 ms: um carimbo de folha inteira custa 150 a 200 ms e não se divide.
- Testes: `AutoShapeRedraw`; `HeavyStrokePresent` [4] ficou com o caminho de uma vez.

### Pincelada em segundo plano: mexer em outras coisas não trava (2026-12-30)
Antes, qualquer tecla que não fosse de segurar, qualquer clique em menu e qualquer clique no painel de
camadas parava a janela até a pincelada terminar.
- **Não esperam mais:** atalhos e itens de menu de ferramenta, pincel, cor e vista
  (`LeavesDocumentAlone`, em `shortcuts/shortcut_actions.*`), abrir e fechar menu, escolher outra camada,
  escrever num campo de texto. Com a caneta na mesa, esses encerram o traço sem esperar o cálculo.
- **Continuam esperando:** desfazer, salvar, exportar, fechar, os botões do painel de camadas, soltar algo
  arrastado, e toda tecla ou item fora da lista. Se passar de 150 ms, "Aplicando pincelada…" é pintado
  antes de a janela parar.
- **Medido** (Óleo Real 5000 px, build de desenvolvimento): espera de ~1200 ms; agora o item de menu de
  vista leva ~1 ms e escolher camada ~1 ms. A tecla de ferramenta leva 45 a 150 ms, contra 25 a 95 ms
  sem traço nenhum: é o custo da própria troca.
- Achado pelo teste: fechar um menu também manda `QEvent::Close`, que contava como fechar o programa.
- Teste: `StrokeWorkerWindowUi`.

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

(Nota de 2026-12-24: a troca abaixo estava descrita, mas não estava no código; entrou nesta data.)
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

### Mover: arraste no ritmo da tela (2026-12-23)

- **Um deslocamento por quadro:** o movimento só anota a posição (`MoveTool::RequestMove`); a repintura
  desloca as camadas (`CanvasToolDispatcher::ApplyPendingMove`). Soltar aplica o que faltava antes de gravar.
- **Só recompõe o que está à vista:** o arraste passou a usar `MarkTilesDirty`, como o traço. Antes
  recompunha a camada inteira a cada movimento. O que está fora espera aparecer.
- **`SparseGrid::Translated` por ladrilho de destino:** escreve cada um uma vez, sem zerar antes
  (`Tile::Uninitialized`), com até 4 threads a partir de 32 ladrilhos. Ladrilho que fica vazio é descartado
  sem esvaziar a reserva de buffers: com borda vazia (todo desenho comum) ela era jogada fora a cada
  movimento. Vale também para a seleção e as setas.

`move_window_probe` (nova; a tela de verdade, offscreen, processador), 3 camadas, folha 4096², mediana de
três rodadas alternadas, ms. "Rajada" = 8 movimentos antes de um quadro, por movimento:

| Caso | evento antes → depois | rajada antes → depois | soltar antes → depois |
|---|---|---|---|
| Cheia, 25% | 42,3 → 30,5 | 34,5 → 3,4 | 11,2 → 10,3 |
| Cheia, 100% | 35,1 → 17,5 | 35,4 → 2,3 | 6,9 → 3,0 |
| Desenho, 25% | 19,2 → 11,2 | 17,0 → 1,4 | 5,1 → 4,4 |
| Desenho, 100% | 17,7 → 8,9 | 16,8 → 1,2 | 3,1 → 2,8 |

Só a ferramenta (`move_bench_probe 2 4096`): 12,6–12,9 → 8,4–8,5 ms, mesmos hashes. Testes: pixel a pixel e
posição anotada em `MoveTool`; tela igual à recomposta do zero em `GroupGesturesUi` [2b] (também com
`DRAW_GPU_VIEW=1`, à mão). Suíte 74/74. Não conferido com caneta, nem no Windows.

### Liquify, Linework e setas: só o que está à vista (2026-12-23)

- **Recompor na repintura:** os três marcam o trecho sujo (`CanvasRenderHandler::MarkRectDirty` /
  `MarkTilesDirty`) em vez de recompor na hora; o que está fora da vista espera aparecer.
- **Liquify:** durante o gesto a tela repinta só o pedaço alterado, como no traço; antes a vista inteira era
  remontada a cada evento. Ao soltar, volta ao cache da vista.
- **Linework, nó:** um arraste por quadro (`ApplyPendingDrag`; soltar aplica o que faltava).
- **Linework, rasterizador:** pixel já coberto por inteiro é pulado (nenhuma cápsula passa de 1 e a cor é a de
  quem chegou primeiro) e os ladrilhos saem em até 8 threads. Vale para abrir arquivo, desfazer e sala.

`gesture_window_probe 4096 16` (nova; offscreen, processador), média de duas rodadas alternadas, ms. "Rajada" =
8 eventos antes de um quadro, por evento. Mesmos hashes nos dez casos:

| Caso | evento 25% | evento 100% | rajada 25% | rajada 100% |
|---|---|---|---|---|
| Liquify 200 px | 9,9 → 0,6 | 1,4 → 0,7 | 1,6 → 0,5 | 0,6 → 0,4 |
| Liquify 1000 px | 13,6 → 4,6 | 6,9 → 6,4 | 5,6 → 3,9 | 4,4 → 4,1 |
| Linework, linha 4 px | 36,8 → 12,5 | 12,6 → 4,3 | 9,8 → 1,5 | 9,0 → 0,5 |
| Linework, linha 40 px | 176,8 → 19,7 | 178,3 → 11,4 | 156,2 → 2,5 | 154,6 → 1,3 |
| Setas do Mover | 18,1 → 18,7 | 11,5 → 8,4 | 10,0 → 6,4 | 9,2 → 5,3 |

Sem ganho: seta com um toque por quadro e a folha inteira à vista; liquify de 1000 px em 100% (o custo é
deformar, não compor). Testes: `StrokeRepaint` 7 (tela igual à recomposta do zero durante e depois dos três
gestos) e `LineworkModel` 6b (hash do rasterizador de antes). Não conferido com caneta, nem no Windows.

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


### Traço pesado de convidado sem travar o anfitrião (2026-12-30)

O anfitrião pintava de uma vez tudo o que chegava num quadro, e no fim do traço soltava de uma vez o
que o estabilizador segurava e comprimia os ladrilhos num núcleo só. Agora:

- `CoopHost::ContinueStroke` (`net/coop_host_stroke.cpp`) pinta por até `kReadSliceMs` e devolve a vez; a
  conexão só lê o próximo quadro daquele participante quando não sobra nada (`SetFinishHandler`).
- `BrushEngine::StepStrokePath` solta o fim do traço um carimbo por vez, com o mesmo resultado.
- `BroadcastCommit` comprime os ladrilhos em paralelo.
- O que falta pintar fica em `LinkState`: sobrevive à queda e à retomada.

Maior parada do laço do anfitrião, folha 6000×6000, pelo servidor de salas (sonda `coop_session_probe`
`host-online`/`guest-online`, sem janela; antes → depois):

| Pincel | Linux (convidado no Wine) | Wine (convidado no Linux) |
|---|---|---|
| Caneta 3000 px | 106 → 14 ms | 214 → 38 ms |
| Pincel d'água 2000 px | 91 → 25 ms | 200 → 43 ms |
| Óleo Real 1500 px | 865 → 73 ms | 797 → 69 ms |

Com a janela inteira do anfitrião (rede local, 1920×1080, Óleo Real 1000 px): 140 → 24 ms, e o traço
todo 233 → 253 ms. Os documentos terminam iguais nos dois lados. Teste: `CoopHeavyGuest`.

### Traço pesado: a fila também na sala (2026-12-31)

Quem pintava com pincel pesado numa sala ficava com a janela presa, porque ali a fila era desligada.
- **Por que pode:** cada ponto vai para a rede no momento em que é pintado, então a sala vê a mesma ordem. O
  que chega dos outros no meio cai num traço em andamento, caso que a réplica e o anfitrião já tratavam.
- **O que precisou de cuidado:** a troca do documento inteiro (mudar o tamanho da folha, voltar de uma queda)
  encerra o traço; agora esvazia a fila antes, senão ele saía cortado (`OnDocumentAboutToReload`).
- **Medido** (Óleo Real 1000 px, 3840×2160, 40 movimentos de uma vez, Debug, rede local, sem placa), maior
  parada da janela: anfitrião 365–395 → 49–59 ms, com o traço no mesmo tempo; convidado 342–385 → 82–87 ms;
  convidado com estabilizador 353–356 → 104–106 ms. No convidado o traço passou de ~375 para ~655 ms, mas o
  anfitrião do teste roda no mesmo processo e pinta junto: esse tempo não é só da janela.
- Teste: `CoopStrokeQueueUi` (outra pessoa pintando por cima, desfazer, troca da folha, sala que acaba e que
  abre com fila pendente). Não coberto: caneta de verdade e servidor de salas.

### Forma automática em fatias também na sala (2026-12-31)

- **Como vai para a sala:** em dois envios, que são um passo só de desfazer. Primeiro os ladrilhos sem o traço
  à mão (`SubmitDelta`), depois a forma como um traço ao vivo, com os mesmos pontos (`joined_stroke_end`). O
  que os outros pintam no meio cai num traço em andamento, como sempre. A versão do protocolo não mudou.
- **Medido** (Óleo Real 1000 px, 3840×2160, Debug, rede local, sem placa), maior parada da janela: anfitrião
  679–698 → 64–67 ms; convidado 663–683 → 93–96 ms.
- **Se outra pessoa pintar no mesmo lugar no instante de soltar**, o anfitrião pode recusar a retirada do traço
  à mão do convidado: ficam os dois, traço e forma. Antes a forma inteira era recusada.
- **Pincel de borrar sem camada:** a camada apagada, escondida ou travada no meio do traço fazia os sub-passos
  se chamarem sem fim (`BrushEngine::StampDab`). O traço agora só deixa de pintar.
- **Refazer na sala:** desfazer, refazer e desfazer de novo deixava o traço de baixo sem volta ("Outro
  participante alterou essa área"), e um Ctrl+Z por baixo de um traço refeito por outra pessoa o apagava
  (`CoopAuthority::ApplyRedoRequest`).
- Testes: `CoopStrokeQueueUi` (forma com outra pessoa pintando no meio, desfazer e refazer, folha trocada, camada
  apagada, sala que acaba), `CoopRedo`, `SmudgeDirection`. Não coberto: caneta de verdade e servidor de salas.

### O que cada entrega acrescentou aos testes (até 2026-12-29)

Veio do `AGENTS.md` da raiz, que tinha virado um diário. O cadastro (`Program/tests/suite_*.cmake`)
diz em que conjunto cada um está; teste novo se explica lá, não aqui.

**Motor, camadas e arquivos**
- F2: replay determinístico. F8: as suítes de Linework.
- Falta de memória no meio do traço: `LowMemoryStroke` e `MemoryReserve`. Rascunho por thread: `ThreadScratch`.
- F25: `LayerMask`, `LayerMaskUi` (máscara de camada); máscara de pasta: `FolderMask`.
- F38/F39: `LayerTree` (grupos aninhados e alvos do gesto) e `GroupGesturesUi` (mover e Ctrl+T em grupo).
- F52: `LayerMerge` (mesclar visíveis e achatar imagem). Recorte pela pasta inteira: `ClipToFolder`.
  Pasta isolada: `IsolatedFolder` e `IsolatedFolderUi`.
- F53: `BorderStroke` e `GroupBorder` (contorno do pincel e da pasta). Contorno de pasta ao riscar:
  `GroupOutlineRepaint`.
- F44: `test_canvas_resize`. F51: `CanvasReorient` e `CanvasReorientUi` (girar e espelhar o documento),
  `CanvasContextMenu` (clique direito) e `TransformMirror` (no quadro do Ctrl+T).
- F22: `Liquify` (núcleo) e `LiquifyUi` (na janela real: uma camada, pasta, camadas marcadas e os ganchos da sala).
- Mesclagem em SSE2: `test_blend_row_normal`, `test_blend_row_modes` e `ColorBlendPixel` (por pixel, igual à de
  referência).
- Leitura e gravação: `PsdReader`, `KraReader`, `PsdWriter`; arquivo pequeno que pede memória demais, `HostileFiles`.
- Queda e encerramento: `CrashLog` (o teste derruba a si mesmo num processo à parte), `SessionMarker` (aviso de que a
  sessão anterior caiu), `SessionEnd` (o sistema encerra com desenho aberto), `ClipboardExit` (copiar e encerrar;
  confere o código de saída), `LogRotation` (um `draw.log` por abertura).
- Gravação do layout e das preferências em segundo plano: `BackgroundSave`.
- `ProbesSmoke` cobre as sondas de medição num cenário mínimo.

**Pincéis**
- F12 a F21: `test_dab_variation` (F17), `test_sketch_mode` (F18), `test_brush_texture` (F19), `test_smudge_mix`
  (F21), `test_brush_param_catalog` (F21a), `test_bristles` (F21g), `test_wet_paint` (F21h), `BrushStore` e
  `BrushPack` (F21i).
- Editor: `test_brush_editor` e o conjunto `BrushEditorEngine` com `test_ribbon`, `test_texture_procedural`,
  `test_tip_procedural`, `test_color_jitter` e `test_sensors`.
- Importação: `test_abr_reader`, `test_abr_import`, `test_gbr_reader`, `test_krita_brush_import`, `test_zip_reader`.
- F26: `test_auto_shape` e `test_auto_shape_ui`. F40: `test_brush_organization` (tópicos e tags; depois também o ícone
  importado da F34b). F47: `BrushValueTyping`. F36c: `BrushDragUi` (Ctrl+Alt + arrastar). F62: `ToolPanelDocksUi`.
- F34c: `BrushFavorites`; na mesma entrada, cinco provas da ordem única (F34e) e duas da F34f (menu do atalho e atalho
  de teclado do pincel).
- Cor transparente como borracha: `TransparentColor`. Dedo e Desfoque em área vazia: `EmptyAreaStamp`. Carimbo grande
  fixado por hash: `LargeDabGolden`; leitura fora da folha do óleo gigante: `GiantSmudgeGolden`.
- Traço pesado: `HeavyStrokePresent` (a tela acompanha), `StrokeQueueUi` (fila de eventos da caneta), `StrokeWorkerUi`
  (prova da pincelada em segundo plano). Repintura do traço: `test_stroke_repaint`; anel do cursor em faixas:
  `test_cursor_ring_region`.

**Ferramentas e entrada**
- Balde: `test_bucket_options` (F23a/F23b), `test_bucket_reference` (F23c), `test_bucket_gestures` (F23e) e
  `BucketShape` (F63, forma à mão preenchida).
- `ShapeUi` (F54), `Gradient` e `GradientUi` (F55), `SymmetryUi` (F41e, espelho e radial), `GuideUi` (F41c/F41d, régua
  e perspectiva), `GuidePathUi` (F41d/F41g, elipse, curva e várias réguas), `SelectionStroke` e `SelectionBrushUi` (caneta e borracha de seleção).
- Ctrl+T: `TransformFrameZoom` (quadro com tamanho fixo na tela) e `TransformEdge` (a borda).
- Caneta: `InputFilter` (F45, toque e cópia da caneta não pintam), `PenButtonsUi` (F48), `PressureCurveUi` (F49).
- Memória de seleção por categoria: `test_tool_selection_memory`.

**Interface**
- `test_shortcut_registry` e `test_shortcuts_ui` (F12), `test_theme_editor` (F16), `test_user_settings`,
  `test_workspace_profiles` e `test_workspace_profiles_ui` (F9a/F9b/F9c), `test_update_check` (F37).
- `UiTranslation` (tradução), `MenusUi` (ordem e letras de acesso sem repetição, nas duas línguas; menus e Preferências
  cabendo em tela pequena), `RecentFilesUi` (F50), `ExportUi` (F42a/F42b, sem o papel e camada por camada),
  `HistoryPanelUi`.
- Lista de camadas: `LayerListScroll` (não sai do lugar) e `LayerDrop` (soltar entre duas pastas).
- Cor: `test_view_grayscale`, `test_reference_image` e `test_color_palette` (F28/F29/F30), `ColorWheelShapes` (F43),
  `RecentColorsUi`, `EyedropperLoupeUi` (lupa) e `ReferenceEyedropperUi` (conta-gotas único).
- F40d a F40f: `AssetsLibrary`, `AssetsPack`, `AssetsLibraryUi`, `AssetsPackUi` e `ReferenceLibraryUi`.

**Placa de vídeo** (`docs/GPU.md`)
- `GpuView` (F64a, a vista), `RightAngleView` (vista espelhada ou em ângulo reto, desenhada em pé e virada por cópia
  exata), `GpuSurface` (F64b), `GpuDab` (F64d, compara com o processador por tolerância).
- `GpuStatus` (quem desenha cada frente e por quê), `DabCapabilities` (negociação do carimbo), `GpuDevices` (seletor de
  placa), `LayerSandwich` e `GpuResidentUi` (camada residente), `GpuStrokeLanding` (soltar um traço gigante sem parar a
  janela).

**Draw Coop**
- F35: `test_coop_resume` e `test_coop_resume_ui`. Traço e fila: `CoopSymmetry` (F41f), `CoopCommitDiff`,
  `CoopConnectionLanes` e `CoopQueue`. Desfazer por participante: `CoopUndoQuota`; antes da
  confirmação, em fio com atraso: `CoopUndoPending`.
- Gestos e camadas: `CoopMask` (F25), `CoopLiquify` (F22), `CoopBorder` (F53), `CoopResize` (F44d),
  `CoopGroupGesture` (F39d) e `CoopMergeSession` (F52).
- Segurança: `CoopGuestGuard` (convidado contra anfitrião abusado), `CoopSecure` (senha provada pelos dois lados e
  conexão cifrada, protocolo 15), `CoopRemovePeer` (expulsar e banir), `CoopLineworkLimits`.
- Salas online (F66): `CoopTransport`, `CoopOnlineRoom` e `CoopRoomsUi`; servidores guardados: `CoopServers`.

---

## Travada ao trocar de cor: gravações fora da thread da interface (2026-12-23)

Relato de usuário. 250 ms depois de trocar de cor a janela gravava `draw_layout.bin` e `workspaces.bin`, e
400 ms depois da pausa das recentes, `settings.bin`. Cada um com `fsync` duas vezes e cópia `.bak`, na thread da
interface: a parada caía em cima do traço seguinte. Mexer em painel, estabilizador e opções do balde pagava o
mesmo.

- `io/background_save.{hpp,cpp}`: uma fila por processo, sem Qt, em ordem; pedido novo do mesmo arquivo
  substitui o que ainda espera. O estado é copiado na interface e gravado na outra thread.
- Quem lê ou grava direto um desses arquivos chama `BackgroundSave::Shared().Wait()` antes, e fechar também
  espera: a gravação continua atômica e nada se perde ao sair.
- As ações explícitas (Preferências, criar/renomear/excluir perfil) continuam gravando na hora.

Maior parada depois da troca (`color_change_probe`, janela inteira, build Debug, lista de recentes cheia):

| Disco | antes | depois |
|---|---|---|
| SSD (btrfs) | 21 ms, e mais uma de 10 ms | 1 ms |
| `fsync` atrasado em 30 ms (simulado) | 121 ms, e mais uma de 60 ms | 1 ms |

Não medido no Windows: que era isto o que o usuário sentia é dedução.

## F64 — GPU (vista, carimbo e camada residente) — histórico (2026-12-21/22)

> Movido de `docs/GPU.md` em 2026-12-22. O guia atual (`docs/GPU.md`) descreve como o código é
> hoje; aqui ficam as medições, decisões e tentativas datadas que levaram até ele.

### 3.0 Primeiras entregas: F64a e F64d (2026-12-21)

> Movido do `ROADMAP.md` em 2026-12-22, sem as pendências, que continuam lá. É o estado do primeiro
> dia: vários limites abaixo caíram depois (dedo simples, Desfoque, pintura, seleção, transparência
> travada, teto de 1024 ladrilhos, volta dos pixels a cada evento; ver §3.2 a §3.16).

**F64a — a vista do canvas pela placa (entregue em 2026-12-21).** Preferências → "Desenhar a tela
pela placa de vídeo (BETA)", desligada de fábrica. O cache da vista (`CanvasViewportCache::Build`)
passa por `CanvasGpuView`: com a opção ligada e zoom abaixo de 100% ou vista girada, a placa desenha
o fundo, o papel e os ladrilhos já compostos (um ladrilho por textura, enviada só quando a imagem
do ladrilho muda) e a imagem volta para o cache; o contorno da folha e todas as sobreposições
continuam no QPainter. Ladrilhos compostos, documento, histórico, sala e exportação não mudam.
Código: `ui/canvas/canvas_gpu_view.*` (regra e volta ao caminho de sempre),
`ui/canvas/canvas_gpu_state.*` (OpenGL 3.3 de mesa pelo QtGui, sem módulo novo do Qt),
`io/user_settings_display_io.*` (apêndice `DRAWDSP1` no fim do `settings.bin`). Teste: `GpuView`
(conjunto `HeadlessUi`) e o campo novo em `UserSettings`.

Medido com `view_bench_probe` (folha 3840×2160 cheia, RX 9070 XT, mediana de 9, já com a leitura
de volta da imagem; "hoje" é o QPainter):

| Vista | 1920×1080 | 2560×1440 | 3840×2160 |
|---|---|---|---|
| Folha inteira na janela | 7,9–8,5 → 0,8–0,9 ms | 6,1–6,3 → 1,4–1,6 ms | |
| 100% girada 15° | 4,0–6,1 → 0,7–0,8 ms | 12,0–13,0 → 1,2–1,4 ms | 24,8–25,0 → 3,6–5,2 ms |
| 100% sem giro (fica no de sempre) | 0,3 contra 0,7–0,8 ms | 0,8–0,9 contra 1,4 ms | 3,5–3,7 contra 6,3–6,4 ms |

Diferença entre as duas imagens numa folha de degradê: média de 0,5–0,6 nível por canal; o máximo
(105–222) fica na borda da folha, que a placa desenha sem suavização. A primeira vista paga a
criação do contexto e o envio dos ladrilhos (50–140 ms com 135 ladrilhos).

**Testes nos dois modos (2026-12-21).** `DRAW_GPU_VIEW=1` liga a vista pela placa sem passar pelas
preferências. Dez testes que olham a tela têm uma segunda entrada no CTest, `<Nome>.Gpu`, que roda
o mesmo teste com a variável (`draw_suite_gpu_variant` em `suite_ui.cmake`): `GpuView`,
`StrokeRepaint`, `GroupOutlineRepaint`, `CursorRingRegion`, `UiInteractions`, `CanvasReorientUi`,
`TransformFrameZoom`, `ViewGrayscale`, `LineworkUi` e `GroupGesturesUi`. Suíte: 68/68.
Rodar a suíte inteira com a variável achou um defeito: durante o traço o widget repintava a
vizinhança do carimbo pelo QPainter enquanto o resto da tela vinha da placa, com filtros
diferentes (`StrokeRepaint` falhava em 50%). Agora `CanvasGpuView::PaintContent` faz a repintura do
traço pela placa também (desenha só o trecho, com recorte, e traz só ele de volta).
Custo medido dessa repintura no traço leve (caneta de 12 px, janela 1280×720, folha 3840×2160 a
30%): ~0,45–0,5 ms por evento contra ~0,07 ms do QPainter. Com pincel gigante, cada repintura
reenvia os ladrilhos sujos: ~7 ms com os 135 ladrilhos da folha sujos.
Fora das rodadas `.Gpu`: `StrokeQueueUi` e `HeavyStrokePresent`, que medem tempo. No modo da placa
o traço leve de 40 eventos passa dos 16 ms do tique de alcance e o teste conta um ponto a mais.
Os testes de pincel não têm modo da placa: carimbo e Dedo pela placa existem só na sonda.

Limites declarados da F64a:
- Só entra com zoom abaixo de 100% ou vista girada. Em 100% e em zoom acima de 100% sem giro o
  caminho de sempre ganha ou empata (a placa paga a leitura de volta).
- Papel transparente e vista em preto e branco (F28) ficam no caminho de sempre.
- Mais de 1024 ladrilhos visíveis (folha acima de ~8000² inteira na janela) fica no de sempre:
  seriam mais de 256 MB de textura.
- Borda da folha serrilhada na vista girada; a emenda entre ladrilhos usa filtro por ladrilho
  (sem costura como a `DrawTileSeams`). Nenhuma das duas foi conferida a olho.
- Durante o traço a repintura da vizinhança do carimbo fica mais cara (~0,5 ms contra ~0,07 ms
  por evento) e, com pincel gigante, reenvia os ladrilhos sujos a cada repintura (~7 ms com a
  folha 4K inteira suja). Não medi o efeito disso num traço pesado de verdade.
- Sem OpenGL 3.3 de mesa, ou se a criação do contexto falhar, a sessão fica no caminho de sempre
  sem aviso ao usuário.

**F64d — carimbo do Óleo Real pela placa (primeira versão entregue em 2026-12-21, por decisão
explícita do usuário).** Preferências → "Pintar o Óleo Real pela placa de vídeo (BETA)", desligada
de fábrica; `DRAW_GPU_STAMP=1` força. O motor ganhou uma interface sem Qt, `DabAccelerator`
(`brush/dab_accelerator.hpp`): com um acelerador aceito no começo do traço, a absorção do patch de
mistura e a conta por pixel do carimbo saem dele; o motor continua decidindo onde cai cada carimbo,
que ladrilhos ele toca, as cópias do desfazer e o que ficou sujo. Sem acelerador o motor é o de
antes (os testes exatos rodam assim). `GpuDabAccelerator` (`ui/brush_gpu/` na época; hoje `ui/gpu/`) mantém a camada riscada
numa textura do tamanho da folha, enviada ladrilho a ladrilho conforme o traço chega, e devolve os
pixels aos ladrilhos ao fim de cada passo do motor (e antes da repintura no meio do passo).
Aceita: dedo com patch de mistura (pigmento, perceptual ou regular com tinta própria), ponta redonda
ou customizada girada, textura, patch em blocos. O shader repete o dither do motor.

Medido com `oil_gpu_bench_probe 9999 10` (Óleo Real, folha 9999×9999 cheia, RX 9070 XT, 10 eventos
andando 10% do diâmetro, uma rodada; tempo do motor por evento, já com a volta aos ladrilhos):

| Pincel | Processador | Placa | Diferença máxima entre os documentos |
|---|---|---|---|
| 600 px | 8,9 ms | 0,7 ms | 1 nível |
| 1500 px | 69,8 ms | 3,3 ms | 1 nível |
| 5000 px | 709,5 ms | 52,2 ms | 1 nível |

Teste `GpuDab` (seis pincéis, 24 eventos): diferença média de 0,002 a 0,007 nível por canal e
máxima de 1 a 2 níveis; a placa repetida dá o mesmo documento; pincel fora do acelerador sai igual
ao de sempre. `brush_engine.cpp` caiu de 413 para 363 linhas (o carimbo foi para
`brush_engine_stamp.cpp`).

Limites declarados:
- Só o dedo com patch de mistura. Caneta, aerógrafo, Pincel Óleo (modo Pincel), aquarela,
  marcador, borracha, desfoque, dedo regular sem tinta, cerdas, fita, contorno, tinta molhada e
  mistura dentro da ponta ("Borrão de Óleo") seguem no processador.
- Fica no processador também com seleção ativa, transparência travada, pintura na máscara,
  simetria ligada, dentro de sala e na pincelada em segundo plano (outra thread).
- O pixel gravado difere do processador (1 a 2 níveis no medido). `HeavyStrokePresent` e
  `StrokeWorkerUi` falham com `DRAW_GPU_STAMP=1`: um espera o traço lento, o outro o hash exato.
  Replay e goldens continuam valendo só no processador.
- Memória de vídeo: a camada (4 bytes por pixel da folha) fica alocada entre traços; mais a caixa
  do carimbo e o patch durante o traço. Teto de 1,5 GB por traço e do lado máximo de textura da
  placa; acima disso o traço fica no processador, sem aviso.
- Todo ladrilho tocado conta como alterado (o desfazer e a recomposição não encolhem para o que
  de fato mudou).
- A medição é do motor: composição e pintura da tela continuam no processador e passam a ser a
  maior parte do tempo no pincel gigante. Não foi medido na janela de verdade.
- 22 constantes de GLSL (curva sRGB, dither) entraram como literais em `gpu_dab_shaders.hpp`:
  são o espelho das de `brush/color_mix.cpp` e `brush_tile_stamper_math.hpp` (G7: ui 1140 → 1163).

Protótipos que levaram a esta entrega (`stamp_gpu_probe`, fora do motor):

  Protótipo medido em 2026-12-21 com `stamp_gpu_probe` (folha 3840×2160 cheia, RX 9070 XT, mediana
  de 7, dureza 0,5, densidade 0,6; o protótipo não é o motor, só a mesma borda e a mesma mistura
  do modo Cor em ponto flutuante de 32 bits, sem dither):

  | Pincel | Motor, Cor | Motor, Dedo¹ | Motor, Dedo com pigmento¹ | Placa, Cor | Placa, Cor + ler de volta |
  |---|---|---|---|---|---|
  | 200 px | 0,5 ms | 1,9 ms | 1,0–1,2 ms | 0,05–0,06 ms | 0,13–0,15 ms |
  | 600 px | 1,1–1,2 ms | 6,5–6,9 ms | 6,6–6,7 ms | 0,06–0,07 ms | 0,25–0,30 ms |
  | 2000 px | 4,1–4,3 ms | 37–38 ms | 95–98 ms | 0,14–0,17 ms | 1,4–1,5 ms |
  | 5000 px | 8,9–9,4 ms | 82–85 ms | 182–187 ms | 0,24–0,27 ms | 6,2–6,3 ms |

  ¹ Por evento da caneta que anda 5% do diâmetro; pode conter mais de um carimbo. Na placa, uma
  carga parecida com a do Dedo (copiar a caixa, ler deslocado e misturar) custou 0,06–0,25 ms por
  carimbo e 0,13–3,4 ms com a leitura de volta; **não** é o Dedo nem a mistura de pigmento de
  verdade, que não foram escritos para a placa.

  Pixels do modo Cor, motor contra placa, um carimbo em folha limpa: 52–79% dos pixels tocados
  diferem, por no máximo 2 níveis (média 0,5–0,9 nível). É o dither do motor contra o
  arredondamento da placa; todo teste de hash de pincel deixaria de passar.

  O que a medição diz: (1) trazer os pixels de volta a cada carimbo come quase todo o ganho no
  pincel gigante do modo Cor (9 → 6 ms), então a camada riscada tem de morar na placa durante o
  traço e voltar para a memória só no fim (depende da F64b/F64c); (2) o ganho grande está no Dedo
  e no pigmento, que são justamente os que faltam escrever e medir de verdade; (3) nada disso
  mede o custo de manter texturas de camada, selos de histórico e a sala.
  **Dedo de verdade na placa (2026-12-21, mesma sonda).** Modo regular, sem tinta própria: patch
  de tinta em ponto flutuante que absorve a folha antes de pintar, depósito em pré-multiplicado
  por mistura de duas fontes, patch em blocos com leitura bilinear acima de 2048 células. A
  referência são as peças do próprio motor (`SmudgeAccumulator` + `BrushTileStamper::StampBatch`)
  nos mesmos 12 pontos seguidos, cada um andando 2,5% do diâmetro:

  | Pincel | Motor, por carimbo | Placa, por carimbo | Pixels com mais de 2 níveis | Diferença máxima / média |
  |---|---|---|---|---|
  | 200 px | 0,46 ms | 0,07 ms | 2,9% | 6 / 1,2 |
  | 600 px | 1,2 ms | 0,07 ms | 24% | 7 / 1,8 |
  | 2000 px | 7,0 ms | 0,26 ms | 8,5% | 9 / 1,3 |
  | 5000 px | 16,4 ms | 0,32 ms | 1,3% | 5 / 1,1 |

  Trazer a folha inteira (3840×2160) de volta uma vez, no fim do traço: ~5 ms.
  A diferença de pixels cresce com o número de carimbos: sem o dither do motor, o arredondamento
  de 8 bits se acumula a cada depósito (12 carimbos aqui). Uma versão de verdade precisa repetir
  o dither do motor no shader ou manter a camada riscada em 16 bits durante o traço; nenhuma das
  duas foi testada.
  Fora do protótipo: folha com transparência (a placa guarda pré-multiplicado de 8 bits; o motor,
  cor reta), transparência travada, seleção, ponta customizada, textura, mistura perceptual e de
  pigmento, tinta própria e mistura dentro da ponta. O pigmento, que é o mais pesado no motor
  (95–187 ms por evento em 2000–5000 px), continua sem medição na placa.

### 3.1 Medido na tela de verdade (2026-12-21) — onde o tempo está agora

`stroke_window_probe 9999 12` (Óleo Real pelo `CanvasWidget`, folha 9999×9999 cheia, 1 camada,
janela 1920×1080, plataforma `offscreen`, mediana de 12 eventos andando 10% do diâmetro; "evento" é
do envio do movimento até a tela acabar de repintar):

| Pincel, zoom 10% | Tudo no CPU: evento | Carimbo pela placa: evento | motor | compor | pintar |
|---|---|---|---|---|---|
| 600 px | 10,1 ms | 1,0 ms | 0,7 | 0,1 | 0,1 |
| 1500 px | 72,3 ms | 4,2 ms | 3,3 | 0,4 | 0,5 |
| 5000 px | 756,3 ms | 64,7 ms | 54,2 | 5,1 | 5,6 |

A 100% de zoom os números são os mesmos ou menores (5000 px: 55,6 ms; motor 53,4, compor 0,7,
pintar 1,4). **Compor e pintar a tela somam 16% do evento no pior caso e menos de 1 ms nos
outros**: levar só a composição (A2) ou só a vista (A1 sem a camada residente) para a placa não
muda o que a mão sente.

Dentro do passo acelerado do motor (medição temporária com `glFinish` por etapa, folha 9999²,
12 eventos, já retirada do código):

| Pincel | enviar ladrilhos | absorver o patch | depositar | ler de volta | copiar para os ladrilhos |
|---|---|---|---|---|---|
| 600 px (58 carimbos) | 2,8 ms | 7,3 | 5,8 | 4,1 | 1,2 |
| 1500 px (52 carimbos) | 6,1 ms | 8,4 | 9,3 | 39,0 | 11,3 |
| 5000 px (52 carimbos) | 28,0 ms | 55,5 | 58,9 | **329,3** | **123,1** |

No pincel de 5000 px, ler de volta (27 ms por evento, ~100 MB) e copiar (10 ms) são **72% do passo**;
os três programas da placa somam 23%. É banda de transferência da placa para a memória: não melhora
com shader, só deixando de trazer os pixels a cada evento.

Feito com esse dado: a cópia de volta aos ladrilhos em paralelo a partir de 128 ladrilhos por volta
(`kParallelCopyMinTiles`). `oil_gpu_bench_probe 9999 12`, três rodadas: 5000 px **52,2–53,8 →
46,1–48,3 ms** por evento; 1500 px 3,3–4,3 → 3,4–3,7 (sem mudança). Recusado no caminho: o mesmo
com limiar de 16 ladrilhos piorou o de 1500 px (4,3 → 6,5 ms), porque abrir as threads custa mais
que copiar ~40 ladrilhos.

**O que isso muda na ordem:**

- P3 e P4 **separados** rendem pouco. O que resta de grande (a leitura de volta do pincel gigante)
  só some com os dois juntos **e** a camada residente: tela e composição lendo a camada direto da
  placa, e os ladrilhos recebendo os pixels só no fim do traço.
- Esse ganho é do pincel gigante (acima de ~3000 px). Até 1500 px o evento já custa 1 a 4 ms.
- P5 (mais pincéis na placa) não depende de P3: o carimbo ganha mesmo com a leitura de volta
  (13× a 21× no Óleo Real). É o passo de menor risco com ganho medido.

### 3.2 Camada residente — entregue em 2026-12-21 (no lugar de P3 + P4 como estavam escritos)

A §3.1 mostrou que o que pesa é trazer a caixa do carimbo de volta a cada evento. A saída não
precisou trocar a base da tela (`QOpenGLWidget`) nem compor a pilha inteira na placa:

- **A camada riscada mora na placa durante o traço.** `DabAccelerator::StepEnded()` é o fim de um
  evento; o acelerador residente não faz nada nele. `Flush()` ("ladrilhos em dia agora") fica para o
  fim do traço (`BrushEngine::EndStroke`, antes de podar) e para quem precisar dos ladrilhos antes.
- **A tela mostra só a região riscada a partir da placa.** Para cada ladrilho em que a placa está à
  frente da memória, `GpuStrokeView` desenha `papel ⊕ camadas de baixo ⊕ camada riscada ⊕ camadas
  de cima` e lê de volta **só os pixels da janela** (1 a 8 MB em 1920×1080, contra ~100 MB da caixa
  do pincel de 5000 px). O `CanvasWidget` continua um widget comum: o resultado é pintado por cima
  do conteúdo de sempre (`CanvasStrokeHandler::PaintResidentStroke`).
- **O que está embaixo e em cima não muda no traço**: é composto pelo compositor de sempre
  (`Renderer::ComposeTileStraight`, I6) uma vez por ladrilho e enviado como textura. Não existe um
  segundo compositor: G6 continua com uma linha.
- **Os ladrilhos sujos esperam.** `CanvasRenderHandler::FlushPendingDirtyTiles` não recompõe
  enquanto o traço está residente; ao soltar, os pixels voltam de uma vez e tudo é recomposto.

Quando vale (`render/layer_sandwich.{hpp,cpp}`, `ResolveLayerSandwich`): a camada riscada usa
mesclagem Normal, sem máscara, sem recorte, sem cor de camada e sem contorno (nem dela nem de pasta
em volta); nada acima dela usa modo de mesclagem nem está recortado por ela. Modo de mesclagem
**abaixo** não atrapalha. Papel transparente e vista em preto e branco também tiram o traço do modo
residente (`GpuStrokeView::WhyNot`). Fora disso o traço é o da F64d de antes: acelerado, com os
ladrilhos voltando a cada evento.

Medido com `stroke_window_probe 9999 12` (mesma cena da §3.1, plataforma `offscreen`, mediana por
evento; "antes" é o carimbo pela placa devolvendo os pixels a cada evento):

| Pincel | zoom | Tudo no CPU | Antes | Camada residente | Soltar a caneta (CPU → residente) |
|---|---|---|---|---|---|
| 600 px | 10% | 9,9 ms | 1,0 ms | 0,7 ms | 20,1 → 19,6 ms |
| 1500 px | 10% | 71,0 ms | 4,2 ms | 2,1 ms | 36,4 → 26,6 ms |
| 1500 px | 100% | 76,1 ms | 6,1 ms | 4,2 ms | 16,3 → 9,3 ms |
| 5000 px | 10% | 754,0 ms | 64,7 ms | **14,3 ms** | 201,6 → 137,6 ms |
| 5000 px | 100% | 705,5 ms | 55,6 ms | **13,9 ms** | 87,3 → 82,3 ms |

Uma rodada de 12 eventos por linha. O tempo de soltar inclui trazer de volta o traço inteiro.

Provas:

- `LayerSandwich` (motor): as três partes juntas dão a imagem do compositor com no máximo 2 níveis
  de diferença (o compositor arredonda a cada camada); cada caso que não se separa tem o seu motivo.
- `GpuDab`: o traço residente grava o documento **idêntico, byte a byte**, ao do traço que devolve
  os pixels a cada passo (mesmos programas; muda só a hora de devolver).
- `GpuResidentUi` (janela de verdade, 5 camadas, uma de multiplicar abaixo): a tela a cada evento
  contra o caminho todo pelo processador. 100%: média 0,66 e máxima 2 níveis; 50%: 0,38 e 3;
  200%: 1,00 e 15, com 0,11% dos pixels acima de 6; 100% girada 20°: 0,72 e 35, com 0,03% acima
  de 6. Depois de soltar: máxima 1. Com uma camada de multiplicar acima, o traço sai do modo
  residente e a tela segue certa (máxima 1).

Limites declarados:

- Com escala ou giro, a tela **durante o traço** difere mais nas bordas duras de transparência: a
  placa filtra cada parte e depois compõe; o processador compõe e depois filtra. Some ao soltar.
  O conserto é compor em resolução nativa numa textura e filtrar depois (não feito).
- A região riscada é pintada pela placa por cima de uma tela pintada pelo processador. Em 100% as
  duas caem no mesmo pixel; com escala há a diferença de filtro acima entre o que foi riscado e o
  que não foi, até soltar. Não foi conferido a olho.
- Tudo que lê os ladrilhos da camada riscada **durante** o traço vê o estado de antes do traço. O
  autosave já espera o traço acabar (`StrokeBusy`); o navegador mostra a miniatura atrasada até
  soltar. A pergunta "os ladrilhos estão atrasados?" é uma só, `BrushEngine::TilesDeferred()` (o
  acelerador só declara `DefersTileWriteback()`); quem passar a ler ladrilhos no meio do traço
  chama `BrushEngine::FlushAcceleratedPixels()` antes.
- A volta dos pixels no fim é de uma vez: a caixa do traço inteiro na memória (até 4 bytes por
  pixel da folha, ~400 MB numa folha 9999² toda riscada) e a pausa da tabela ao soltar.
- Máscara, recorte, cor de camada, contorno e modo de mesclagem na camada riscada ou acima dela
  deixam o traço fora do modo residente, sem aviso além do HUD ("ativo" em vez de "ativo, camada
  na placa").
- Medido só em `offscreen` e com uma camada; com camadas abaixo ou acima, o primeiro evento sobre
  cada ladrilho paga a composição dessas partes (não medido).

### 3.3 Escolher a placa — entregue em 2026-12-21

Pedido do usuário: quem tem notebook com placa integrada e dedicada precisa poder mandar o trabalho
para a dedicada, porque a escolha automática do sistema cai quase sempre na integrada (a que
acende a tela). Como o contexto do DRAW não tem janela (o resultado volta por leitura), a placa do
trabalho não precisa ser a da tela.

- **Preferências → Placa de vídeo** (`ui/preferences/gpu_preferences_page.{hpp,cpp}`): tudo de GPU
  numa aba só. Três blocos: a placa usada (seletor), o que a placa faz (as duas opções BETA, que
  saíram da aba Geral) e o estado de agora (`Gpu::Status`, atualizado enquanto a aba aparece).
- **Lista e escolha** em `ui/gpu/gpu_devices.{hpp,cpp}`: `Gpu::ListDevices()` e
  `Gpu::ApplyDevicePreference(id)`. `Gpu::Context` passou a guardar o nome que o driver dá à placa
  em uso (`RendererName`) e a dizer se o sistema já decidiu a placa da sessão (`WasCreated`).
- **Gravação**: apêndice próprio `DRAWGPU1` no fim do `settings.bin`
  (`io/user_settings_gpu_io.{hpp,cpp}`), com o identificador da placa; vazio = automática. Arquivo
  antigo lê "automática".

Como cada sistema escolhe:

| Sistema | Lista | Como a escolha vale |
|---|---|---|
| Linux | uma entrada por placa PCI em `/sys/class/drm/cardN`, com o nome da base `pci.ids` do sistema e a marca de qual é a da tela (`boot_vga`) | `DRI_PRIME=pci-<endereço>` antes de o contexto existir (Mesa); com o driver proprietário da NVIDIA, também `__NV_PRIME_RENDER_OFFLOAD` e `__GLX_VENDOR_LIBRARY_NAME` |
| Windows | os nomes dos adaptadores (`EnumDisplayDevices`), em duas entradas: alto desempenho e economia de energia | o perfil por aplicativo em `HKCU\Software\Microsoft\DirectX\UserGpuPreferences`, a mesma chave de Configurações → Tela → Elementos gráficos; o Windows não deixa apontar uma placa pelo nome |
| outros | vazia | só a automática |

**A troca vale ao reiniciar o DRAW.** O sistema decide a placa quando o contexto de OpenGL é criado
(na primeira vez que a vista ou o carimbo usam a placa); a escolha gravada é aplicada na abertura
do programa, antes disso. A aba avisa quando a escolha do seletor ainda não é a da sessão.
"Automática" não mexe em nada: um `DRI_PRIME` posto à mão, ou uma escolha feita nas Configurações
do Windows, continua valendo.

Verificado nesta máquina (duas placas AMD): a lista mostrou `AMD Radeon 610M` e
`AMD Radeon RX 9070/9070 XT/9070 GRE` (a da tela); pedindo cada uma, o contexto foi criado em
"AMD Ryzen 9 7900 … raphael_mendocino" (a integrada) e em "AMD Radeon RX 9070 XT". Teste
`GpuDevices`: a listagem contra uma pasta de mentira no formato do `/sys` (integrada Intel,
dedicada NVIDIA e um modelo que a base não conhece) e a página contra as preferências que ela
edita, incluindo a escolha gravada de uma placa que saiu da máquina.

Limites declarados:

- **Windows: escrito e compilado para Windows, nunca executado.** Nem a lista, nem a gravação na
  chave do registro, nem o efeito na placa usada foram vistos rodando.
- **NVIDIA com driver proprietário no Linux: não testado** (não há uma nesta máquina).
- Não há troca de placa com o programa aberto: seria preciso recriar o contexto e tudo que mora
  nele (programas, texturas, a camada residente).
- O nome vem da base `pci.ids`; sem ela a lista mostra fabricante e números ("AMD (1002:7550)").
- A lista não diz qual placa é mais rápida nem escolhe pela pessoa.

### 3.4 Quanto cada pincel custa hoje no processador (2026-12-21) — a ordem do P5

`brush_cost_probe 6000 8`: cada pincel de fábrica riscando numa folha 6000×6000 cheia, tempo do
motor por evento da caneta (mediana de 8 eventos andando 10% do diâmetro; uma rodada), e o que o
traço usa que a placa ainda não declarou (`StrokeRequirements` contra
`GpuDabAccelerator::Capabilities`):

| Pincel | 600 px | 1500 px | 5000 px | Falta para a placa |
|---|---|---|---|---|
| Desfoque | 9,7 ms | 59,1 ms | **623,1 ms** | desfoque |
| Borrão de Óleo | 9,1 | 70,8 | **608,1** | mistura dentro da ponta |
| Óleo Real | 8,2 | 72,6 | 594,5 | nada (já vai pela placa) |
| Borrão / Smudge | 5,1 | 24,0 | **170,7** | dedo sem mistura |
| Renda (Fita) | 2,4 | 14,1 | 138,6 | modo Cor, fita |
| Pincel de Tinta | 1,6 | 10,3 | 95,4 | modo Cor, pincel que carrega tinta |
| Cerdas | 1,2 | 5,6 | 44,8 | modo Cor, pincel que carrega tinta, cerdas |
| Aquarela Suave | 0,8 | 3,1 | 18,1 | modo Aquarela |
| Aerógrafo | 0,8 | 2,6 | 17,5 | modo Cor |
| Marcador | 0,9 | 2,7 | 17,3 | modo Marcador |
| Pincel Óleo | 0,9 | 2,9 | 15,9 | modo Pincel |
| Lápis Sketch | 0,8 | 1,6 | 12,0 | modo Cor |
| Pincel Chato | 0,7 | 2,2 | 10,9 | modo Cor |
| Caneta Tinta | 0,6 | 2,1 | 8,9 | modo Cor |
| Borracha | 0,2 | 1,0 | 6,1 | borracha |
| Corrente | — | — | — | modo Cor, ponta animada (o espaçamento dela é maior que o passo da sonda: não carimbou) |

O que a tabela diz:

- **Os pincéis de mistura e arraste são os caros**; os modos simples (Cor, Pincel, Aquarela,
  Marcador, Borracha) custam de 0,2 a 3 ms até 1500 px e de 6 a 18 ms em 5000 px. Levar os simples
  para a placa só muda alguma coisa no pincel gigante.
- **Borrão de Óleo** pesa o mesmo que o Óleo Real e só falta **uma** peça (a mistura dentro da
  ponta): é o próximo com melhor retorno.
- **Desfoque** é o mais caro de todos e não reaproveita nada do que existe (lê os vizinhos, com
  ordem entre carimbos).
- **Borrão / Smudge** (dedo sem mistura) já rodou no protótipo: 16,4 → 0,32 ms por carimbo.
- **Pincel de Tinta** usa o mesmo patch de mistura do Óleo Real, em modo Cor.
- **Fita e Cerdas** pesam, mas são os difíceis: não são um carimbo por passo.

Ordem do P5 por esse número: Borrão de Óleo → Borrão / Smudge → Pincel de Tinta → Desfoque →
(Fita, Cerdas) → modos simples. Seleção ativa e transparência travada entram junto do primeiro,
porque derrubam qualquer um deles para o processador.

### 3.5 Uma camada de comunicação para todas as ferramentas — `Gpu::LayerSession` (2026-12-21)

Pedido do usuário: com a GPU ligada, as ferramentas devem ir pela placa sem que cada uma precise
refazer a ligação com ela. A parte que **não depende da ferramenta** saiu do acelerador do pincel
e virou `Gpu::LayerSession` (`ui/gpu/gpu_layer_session.{hpp,cpp}`):

| O que toda operação pela placa precisa | Onde mora |
|---|---|
| A camada como textura da folha, enviada ladrilho a ladrilho conforme o trabalho chega | `UploadTiles(box)` |
| Onde desenhar: a camada como alvo, e uma cópia do trecho "como estava antes" | `BindLayerTarget()`, `CopyBox(box)` |
| Registrar onde a placa ficou à frente da memória | `MarkAhead(TileRegion)` |
| Devolver os pixels aos ladrilhos, de uma vez, em paralelo | `Flush()` |
| Mostrar na tela direto da placa enquanto os ladrilhos esperam (camada residente) | `BeginResident()`, `PaintResidentOver()` |
| Limites da placa e motivo de recusa (lado de textura, teto de memória, thread) | `Begin()` devolve o motivo |

O carimbo (`GpuDabAccelerator`) ficou só com o que é dele: os dois programas, o patch de tinta e as
máscaras da ponta e da textura. `GpuStrokeView` (a vista da camada residente) foi para `ui/gpu/`
junto da sessão e fala em `Gpu::TileRegion`, não mais no `TileWorkItem` do carimbo.

**Como uma ferramenta nova entra na placa** (liquify, desfoque, transformar, mover):

1. Um objeto pequeno com `Gpu::LayerSession` dentro: `Begin(canvas, grade, memória_extra, maior_lado)`.
2. Para cada passo: `UploadTiles` do que vai ler e escrever, `CopyBox` se lê e escreve no mesmo
   lugar, `BindLayerTarget`, o programa dela, `MarkAhead` do que pintou.
3. `Flush()` quando os ladrilhos têm de valer, ou `BeginResident` para a tela acompanhar sem
   esperar; `End()` ao terminar.
4. Do lado do motor, a interface da ferramenta (como `DabAccelerator` para o pincel) e, no teste,
   a comparação por tolerância contra o processador.

**O que a camada resolve e o que ela não resolve.** Ela tira de cada ferramenta toda a
canalização (cerca de dois terços do que o acelerador do pincel tinha). Ela **não** faz a conta da
ferramenta rodar na placa sozinha: a conta por pixel de cada uma (o que um carimbo, um desfoque ou
um liquify faz com cada pixel) ainda precisa existir como programa da placa. Hoje essa conta existe
duas vezes para o que já foi levado, uma no motor e uma em GLSL, amarradas pelas constantes
compartilhadas (`brush/color_math.hpp`) e pelo teste por tolerância. Para existir uma vez só há
dois caminhos, e os dois são decisão de projeto:

- **Fonte única com o processador como está:** escrever cada conta num subconjunto que é C++ e
  GLSL ao mesmo tempo e incluir o mesmo texto dos dois lados. O motor de hoje usa `double`, tabelas
  e SSE2 e tem goldens fixados por hash; trocar a conta dele pela compartilhada muda os pixels do
  processador (classe 4, com a auditoria de goldens da F13/E4).
- **A placa como motor principal:** a conta existe só em GLSL e o processador vira a alternativa
  (lenta, ou por OpenGL em software). É o desenho dos programas feitos para GPU desde o começo;
  aqui quebra o replay determinístico e os invariantes I8.

Enquanto essa decisão não for tomada, vale o que existe: cada ferramenta levada tem as duas contas
e um teste que as compara.

Verificado: `GpuDab`, `GpuResidentUi`, `GpuStatus` e `GpuDevices` com **os mesmos números de antes
da extração** (a troca é só de organização).

### 3.6 Borrão de Óleo, seleção e transparência travada pela placa (2026-12-21)

Decisão do usuário: **duas contas, testadas** (o processador segue como referência exata; cada
ferramenta levada ganha a conta em GLSL e um teste por tolerância). Primeira leva depois da sessão:

- **Mistura dentro da ponta** (`DabFeature::TipMix`, o que faltava ao Borrão de Óleo). A tinta sob
  o círculo do carimbo é somada na placa por redução em níveis (blocos de 8×8 até 1×1,
  `gpu_dab_tip_mix.cpp`), sem trazer nada de volta. O patch guarda a tinta de antes do puxão; quem
  o lê (o depósito e a absorção seguinte) aplica o puxão na leitura (`PullToTipMean`), o que poupa
  uma passada inteira pelo patch por carimbo. O motor pede pela mesma chamada da absorção
  (`MixPatchAbsorb::tip_radius`, `tip_mix`).
- **Transparência travada** (`DabFeature::LockedAlpha`): a mesma regra de `ApplyMixPixel`.
- **Seleção** (`DabFeature::Selection`): `Gpu::SelectionMask` (`ui/gpu/`), para qualquer
  ferramenta. Retangular vai só pela caixa; por máscara, uma textura de um canal do tamanho da
  folha, enviada ladrilho a ladrilho e guardada enquanto a seleção for a mesma.

Diferença para o processador (`GpuDab`, folha 2048²): Borrão de Óleo 120 / 420 / 2400 px, média
0,001–0,002, máxima 2 níveis; trava e seleção (retangular e máscara), máxima 1.

Tempo por evento, só o motor (`brush_cost_probe 6000 8`, a sonda agora mede também pela placa,
devolvendo os pixels a cada evento):

| Pincel | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| Borrão de Óleo, processador | 8,2 ms | 73,0 ms | 608,2 ms |
| Borrão de Óleo, placa | 1,9 ms | 4,8 ms | 44,8 ms |
| Óleo Real, processador | 8,2 ms | 68,6 ms | 591,0 ms |
| Óleo Real, placa | 0,7 ms | 3,4 ms | 43,4 ms |

A soma da ponta custa ~1,2 ms por evento (a diferença para o Óleo Real), visível nos tamanhos
pequenos. Próximos da ordem medida (§3.4): Borrão/Smudge (dedo sem mistura), Pincel de Tinta,
Desfoque.

### 3.7 Borrão / Smudge (dedo sem mistura) pela placa (2026-12-21)

`DabFeature::SmudgePlain`: o dedo que no processador usa o `SmudgeAccumulator` (cor pré-multiplicada
em sRGB, sem espaço de mistura). Entrou como um modo dos mesmos dois programas (`plain_ink`): a
absorção soma a cor pré-multiplicada e o depósito segue `ApplySmudgePixel`, com a trava de
transparência dele. Patch, ponta, textura, seleção e camada residente são os mesmos do dedo com
mistura. O motor pede com `MixPatchAbsorb::plain`.

Diferença para o processador (`GpuDab`): 120 / 420 / 2400 px, com trava e com seleção por máscara,
máxima 1 nível. O teste passou a comparar só o alfa nos pixels com alfa até 2 dos dois lados: no
dedo de 2400 px, 3 pixels saíram com alfa 1 no processador e 0 na placa, e aí a cor de um lado não
tem par no outro.

Tempo por evento, só o motor (`brush_cost_probe 6000 8`):

| Borrão / Smudge | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| processador | 4,8 ms | 26,3 ms | 173,9 ms |
| placa | 0,9 ms | 3,1 ms | 31,1 ms |

Diferença de comportamento, sem efeito nos pixels: pela placa o motor não sabe se o patch está
vazio (traço que começa no transparente), então os ladrilhos sob o carimbo são criados mesmo que
fiquem transparentes; no processador esse carimbo é pulado.

### 3.8 Pincel de Tinta (pincel que carrega tinta) pela placa (2026-12-21)

`DabFeature::CarryInk`. Não pediu programa novo: no motor o pincel que carrega tinta usa o mesmo
patch de mistura e o mesmo depósito do dedo (`BrushTileStamper::StampBatch` dá prioridade ao patch),
só com a carga vindo de `ink_charge`, e o caminho acelerado de `AbsorbInkPatch` já a calculava.
O que mudou foi a descrição do traço: `ModeFeature` devolve `CarryInk` quando o pincel carrega
tinta, em vez do bit do modo (Cor, Pincel ou Aquarela), porque nesses traços o modo não escolhe a
conta. Sem isso a placa teria de declarar "modo Cor" inteiro para aceitar só este caso.

Diferença para o processador (`GpuDab`): 120 / 420 px nos três modos e com trava de transparência,
média até 0,004, máxima 2 níveis.

| Pincel de Tinta | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| processador | 1,9 ms | 10,7 ms | 95,2 ms |
| placa | 0,3 ms | 1,7 ms | 23,8 ms |

Fora da placa, dos pincéis de fábrica com custo alto: Desfoque (modo próprio, lê os vizinhos),
Renda (fita) e Cerdas (cada cerda é um carimbo do modo Cor com cor própria).

### 3.9 Pincelada em segundo plano e a placa (2026-12-21)

Achado no uso real: com as duas opções ligadas (Preferências → entrada, "pincelada em segundo
plano", e a placa nas ferramentas), o traço de pigmento ia para o trabalhador, que pinta pelo
processador numa cópia do documento e nunca oferece o traço à placa. Sintoma no log: `Carimbo: CPU
(aguardando o traço)` a sessão inteira e ~7 ms por carimbo a 1500 px, com o traço terminando
depois de a caneta soltar.

Regra nova (`CanvasStrokeHandler::WorkerStrokeAllowed`): o traço que a placa aceita (requisitos
todos nas capacidades) não vai para o trabalhador. O que ela não aceita (tinta molhada, cerdas…)
continua indo. Se a placa recusar na hora (memória de vídeo, por exemplo), o traço segue pelo
processador no caminho de sempre, não pelo trabalhador. Prova: `GpuResidentUi`, teste 3.

### 3.10 Teto da vista: de 1024 para 2048 ladrilhos (2026-12-21)

No uso real, a folha 9999×9999 inteira na janela tem 1600 ladrilhos e a vista voltava para o
processador (`1600 ladrilhos visíveis, acima do teto de 1024`). O teto subiu para 2048 (512 MB de
textura, 683 MB com os níveis reduzidos). `view_bench_probe 9999 9999` (a sonda agora aceita o
tamanho da folha), mediana de 9, duas rodadas:

| Cena (folha 9999²) | processador | placa |
|---|---|---|
| 1920×1080, folha inteira | 13,9–15,9 ms | 1,5–1,7 ms |
| 2560×1440, folha inteira | 20,0–21,5 ms | 2,2 ms |
| 3840×2160, 100% girada | 25,0–27,2 ms | 3,5–3,6 ms |

Primeira vista (contexto e envio dos 1600 ladrilhos): 96–110 ms, uma vez.

Diferença de imagem com a folha inteira (zoom de ~10%): média 0,6–0,8 nível, máxima 141–145. A
máxima vem do filtro de redução (o processador e a placa reduzem 10× de formas diferentes) sobre o
padrão ondulado de alta frequência da sonda. Não foi conferida a olho num desenho de verdade.

O teto continua existindo porque o documento vai a 100000 px de lado; acima de 2048 ladrilhos
visíveis seria preciso desenhar de uma versão reduzida da folha, não ladrilho a ladrilho. Ele foi
depois substituído pelo **teto único de memória de vídeo** (§3.12), compartilhado com o carimbo.

### 3.11 Desfoque pela placa e o log do traço (2026-12-21)

`DabFeature::ModeBlur`. O Desfoque não usa patch: cada pixel vai em direção à média dele com os
quatro vizinhos. Entrou como um modo do programa de depósito (`blur_mode`,
`gpu_dab_blur_shader.hpp`), com a cópia do destino levando um pixel a mais de cada lado. As
constantes do desfoque saíram de `brush_tile_stamper_fx.cpp` para `brush/color_math.hpp`.

**Não é a mesma conta, por construção.** No processador o carimbo percorre os pixels em ordem,
ladrilho a ladrilho, e cada pixel já lê os vizinhos de cima e da esquerda alterados no mesmo
carimbo. A placa lê todos como estavam antes do carimbo. Uma segunda diferença: no processador o
vizinho que cairia num ladrilho que não existe vale o próprio pixel; na placa ele vale
transparente. Por isso a tolerância do Desfoque no `GpuDab` é própria (média < 0,2, máxima ≤ 8),
mais larga que a dos outros pincéis.

Medido (`GpuDab`, 120 / 420 / 2400 px, com trava e com seleção por máscara): média 0,06–0,09,
máxima 4–5. A borda com ladrilho que nunca existiu é exercitada pelo teste de borda do Desfoque no `GpuDab`
(folha 512² com um só ladrilho pintado): média 0,27, máxima 4 em 1760 pixels; o teto próprio é 0,5
de média e 8 de máxima.

| Desfoque (`brush_cost_probe 6000 8`) | 600 px | 1500 px | 5000 px |
|---|---|---|---|
| processador | 9,7 ms | 59,1 ms | 636,7 ms |
| placa | 0,3 ms | 1,4 ms | 23,3 ms |

**Log.** A linha "Traço finalizado" passou a dizer quanto do tempo foi do motor e quem pintou:
`150 dabs em 1065.9ms, 310.2ms pintando pela placa (tiles modificados: 101)`. "em" continua sendo
o relógio do traço inteiro, com a mão e a tela.

### 3.12 Teto único de memória de vídeo (2026-12-21)

Antes cada frente tinha o seu teto: a vista parava em 2048 ladrilhos (683 MB com os níveis
reduzidos) e cada sessão de camada confiava em 1536 MB, sem olhar a outra. Numa folha 9999×9999
com pincel de 5000 px a vista (~683 MB), a camada (~400 MB), o patch e a máscara (~100 MB) somavam
perto de 2 GB; numa placa de 512 MB como a Radeon 610M isso não cabe.

- `Gpu::Context` lê a memória total da placa ao criar o contexto: `GL_NVX_gpu_memory_info`
  (memória dedicada; vale para AMD e NVIDIA nesta máquina) e, não havendo, `GL_ATI_meminfo`
  (memória livre no nascimento); sem nenhuma extensão, usa 1536 MB como teto conservador. Guarda
  **3/4** do valor lido (reserva para o driver/sistema) em `MemoryBudgetBytes()`.
- `Gpu::Settings::TextureBytes(Front)` e `TextureBytesInUse()` são a contabilidade única das duas
  frentes. A vista confere, antes de criar o alvo e enviar os ladrilhos que ainda faltam, se
  `vista + carimbo` cabe no orçamento; a `LayerSession::Begin` confere
  `camada + ferramenta + vista + vista residente` contra o mesmo número. Quem não cabe registra o
  motivo em MB e fica no processador (o carimbo cai no caminho de sempre, inclusive com a pincelada
  em segundo plano ligada).
- `SelectionMask::Prepare` solta a textura de máscara quando a seleção deixa de ser por máscara
  (retangular/nula), para não segurar memória antiga.
- Prova: `GpuStatus` simula o carimbo ocupando tudo e vê a vista voltar ao processador com motivo
  do teto único; `GpuDab` (teste do teto único) simula a vista ocupando tudo e vê o carimbo recusar o traço.
  A suíte da placa (14 entradas, incluindo `GpuDab`, `GpuResidentUi`, `GpuStatus`, `GpuDevices` e
  as `.Gpu`) passa inteira com `DRI_PRIME=pci-0000_0e_00_0` na Radeon 610M (512 MB dedicada,
  orçamento 384 MB).

### 3.13 Teto e memória livre (2026-12-21)

O teto de §3.12 usava só a memória **total** da placa, lida uma vez. Medido nesta máquina
(`glxinfo -B`): a RX 9070 XT informa 16384 MB dedicados, mas com outra coisa aberta só 8240 MB
estavam livres; o teto de 12288 MB passava do que havia. O teto agora é
`Gpu::MemoryBudget(total, livre_agora, segurado)`:

- o menor entre **3/4 do total** e **o que o DRAW segura + o que está livre agora**;
- a memória livre é relida a cada conferência (`GL_NVX_gpu_memory_info`, "current available";
  ou `GL_ATI_meminfo`), porque outro programa pode ocupar ou soltar memória a qualquer momento;
- "o que o DRAW segura" é o **maior** total que as duas frentes já seguraram na sessão
  (`Gpu::Settings::MostTextureBytesHeld`), não o do instante.

O terceiro ponto veio de duas tentativas que falharam na Radeon 610M. Com o valor do instante, o
segundo traço seguido era recusado: o driver guarda por um tempo a memória das texturas soltas
para reaproveitar, e nesse intervalo ela não aparece como livre nem é mais contada pelo DRAW. Uma
reserva extra de 3/4 sobre o livre também foi tentada e retirada: encolhia o teto até numa placa
vazia (360 MB em vez de 384 MB na integrada).

Limite conhecido: usar o maior valor já segurado superestima o teto depois que o driver devolve a
memória de verdade, em até esse mesmo valor. Fica sempre abaixo dos 3/4 do total.

Prova: `GpuStatus`, teste 4 (a conta, com os números das duas placas); a suíte inteira na RX
(72/72) e as 14 entradas da placa na Radeon 610M com `DRI_PRIME=pci-0000_0e_00_0`.

### 3.14 Vazamento de texturas da vista (2026-12-22)

Achado no uso real (folha 9999×10809, Aquarela de 5000 px pelo processador, vista afastada): a
vista pela placa foi a ~12 GB, bateu no teto único e ficou presa — não desenhava, não soltava nada
e ainda impedia o carimbo de usar a placa (`a vista já segura 11719 MB`).

Causa: a vista guardava uma textura por **chave de QImage**. A chave muda a cada repintura do
ladrilho, então num traço pesado pelo processador cada quadro criava centenas de texturas novas, e
as antigas só saíam 120 quadros depois — e nem isso quando a vista recusava, porque o contador de
quadros só andava quando ela desenhava. O defeito é anterior ao teto único; o teto o tornou visível.

Correção (`ui/canvas/gpu_tile_textures.{hpp,cpp}`, classe `GpuTileTextures`):

- uma textura por **posição de ladrilho**; quando o ladrilho muda, a mesma textura recebe a imagem
  nova (`glTexSubImage2D`). A vista não segura mais texturas que posições que mostrou;
- antes de recusar por memória, solta o que não está à vista (`DropUnused`); se ainda assim não
  couber, devolve tudo (`DropAll`) em vez de ficar segurando;
- o motivo da recusa não leva mais números que mudam a cada quadro (enchiam o log com centenas de
  linhas iguais).

Prova: `GpuStatus`, teste 2 — cinco rodadas com todos os ladrilhos repintados deixam a memória da
vista igual, e a vista recusada devolve o que segurava. `view_bench_probe 9999 9999` sem mudança
(1,9 / 2,3 ms com a folha inteira).

### 3.15 Modos de pintura pela placa (2026-12-22)

`DabFeature::ModeColor`, `ModeBrush`, `ModeWaterColor`, `ModeMarker`: a conta de `ApplyInkPixel`
em GLSL (`gpu_dab_paint_shader.hpp`), que com a mistura Regular coincide com
`BlendColorPixelReference` e `ApplyMarkerPixel`. Não usa patch.

**Só com mistura de pigmento ou perceptual.** A medição decidiu (`brush_cost_probe 6000 8`, ms por
evento em 600 / 1500 / 5000 px; "placa" devolve os pixels a cada evento):

| Pincel de fábrica | mistura comum, processador | mistura comum, placa | pigmento, processador | pigmento, placa |
|---|---|---|---|---|
| Caneta | 0,7 / 2,1 / 9,5 | 0,2 / 1,8 / 24,2 | 0,5 / 3,2 / 27,1 | 0,3 / 1,7 / 24,1 |
| Aerógrafo | 0,8 / 2,6 / 15,7 | 0,3 / 1,6 / 22,5 | 1,2 / 7,5 / 76,4 | 0,2 / 1,7 / 25,0 |
| Pincel Óleo | 0,8 / 2,7 / 13,5 | 0,4 / 1,8 / 22,8 | 0,8 / 4,8 / 42,9 | 0,4 / 1,6 / 24,4 |
| Aquarela | 0,8 / 2,5 / 15,8 | — | 1,2 / 7,2 / 67,1 | 0,5 / 1,8 / 21,6 |
| Marcador | 0,9 / 2,6 / 16,6 | — | 1,2 / 7,3 / 67,4 | 0,3 / 1,5 / 24,2 |

Com a mistura comum o processador já é rápido e em 5000 px ganha da placa nesta sonda; o
acelerador recusa esses traços em `BeginStroke` (`modo de pintura sem mistura de pigmento: o
processador é mais rápido`). A Borracha ficou de fora pelo mesmo motivo. No uso real, o Aquarela
com pigmento em 5000 px custava 70–85 ms por carimbo no processador.

**Pegar tinta da tela.** O Pincel e a Aquarela leem o pixel sob a ponta a cada carimbo
(`UpdateDabInkDynamics`), e pela placa os ladrilhos podem estar atrasados. O motor pergunta ao
acelerador (`DabAccelerator::ReadPixel`), que copia o pixel para uma textura de 1×1 e lê dela.
Ler direto da textura da camada foi a primeira tentativa e tinha um efeito colateral medido:
depois de um traço assim, **todos** os traços seguintes pela placa ficavam ~5 ms mais lentos por
evento (Pincel Chato 0,3 → 5,4 ms em 600 px, logo depois do Pincel Óleo). Com a cópia de 1×1 o
efeito some (0,3 ms). A causa provável é o driver passar a tratar a textura grande como lida pelo
processador; não foi investigada além da medição.

Diferença para o processador (`GpuDab`, teste 11): 4 pincéis × pigmento e perceptual, aquarela de
2400 px, trava de transparência e seleção — máxima 2 níveis.

### 3.16 O que fica na placa entre traços, e a devolução (2026-12-22)

As camadas do documento **não** vão para a placa uma a uma: ficam na memória do sistema. Na placa
ficam (a) os ladrilhos compostos à vista (§3.14), (b) a camada em que se pinta, durante o traço,
e (c) o resumo de baixo/cima dos ladrilhos tocados, também só durante o traço.

O que sobrava depois do traço era do carimbo: a textura da camada (folha × 4 bytes), a cópia de
trecho (até o lado do maior carimbo ao quadrado × 4) e a máscara da seleção, guardadas "para o
próximo traço" sem prazo. No uso real: `o carimbo segura 526 MB`, contando contra a vista.

- **Por ociosidade:** 5 s depois do fim do traço sem outro começar, o carimbo devolve tudo
  (`GpuDabAccelerator::ReleaseIdleMemory`, `gpu_dab_idle.cpp`; `LayerSession::ReleaseIdle`,
  `SelectionMask::Drop`).
- **A pedido:** quem guarda memória "para depois" registra como devolvê-la
  (`Gpu::Context::AddReclaimer`); a vista chama `Gpu::Context::ReclaimIdle()` antes de desistir da
  placa por falta de espaço. Uma frente não conhece a outra.

Por que não devolver ao fim de cada traço: preparar a camada de novo custa no começo do traço.
`brush_cost_probe 9999 8 comum "Óleo Real"` (a sonda agora mede começo e fim do traço): primeiro
traço na folha, 38–50 ms de começo; traços seguintes com a camada guardada, 8–9 ms. Depois da
mudança os números são os mesmos (41–48 ms / 8,5–9,0 ms), porque traços seguidos continuam
reaproveitando.

Prova: `GpuDab`, teste 12 (devolvida, a camada sai da conta; o traço seguinte dá o mesmo
documento; `ReclaimIdle` faz o mesmo sem conhecer o carimbo). O disparo do relógio de 5 s não
tem teste: só a função que ele chama.

---

### 3.17 Linhas finas durante o traço e textura recusada (2026-12-22)

**Linhas finas.** Com a vista pela placa e zoom afastado, a tela parada reduz a imagem pronta pelos
níveis da textura; o trecho riscado filtrava cada parte com bilinear, e as linhas de 1 a 4 px ficavam
picotadas em blocos em volta do traço até soltar. Agora, quando a vista é da placa, cada ladrilho
riscado é composto em resolução nativa numa textura só (`GpuComposedTile`,
`ui/gpu/gpu_composed_tile.*`) e desenhado pelos mesmos níveis. Com a vista pelo processador
(bilinear) fica o filtro de antes, que é o que combina com o resto da tela.

Tela no meio do traço contra a de depois de soltar (`GpuResidentUi`, teste 5, linhas de 1 px a 30%):
média 2,04 → 0,12 nível e 8,9% → 0,13% dos pixels acima de 6 níveis; o que sobra é o contorno da folha.

Custo por evento (`stroke_window_probe 9999 12`, zoom de 10%, carimbo e vista pela placa, uma rodada
antes e uma depois): 600 px 2,0 → 2,2 ms; 1500 px 4,9 → 6,4 ms; 5000 px **18,1 → 31,6 ms** (tudo no
processador: 792 ms). Tentado e retirado: gerar só os níveis que o zoom lê (5000 px: 29,2 ms, uma
rodada, perto demais do ruído para justificar o código).

**Textura recusada.** `LayerSession::EnsureLayer` guardava a textura e o tamanho mesmo quando o alvo de
desenho falhava; o traço seguinte a tomava por pronta e pintava sem alvo. Agora só vale com o alvo, e
`CopyBox` segue a mesma regra. Um começo recusado também não deixa mais a sessão aberta, o que
impedia a devolução da memória ociosa. Prova: `GpuDab`, "alvo recusado", com
`Gpu::Context::RefuseTargetsForTest`. Os dois testes novos falham sem as correções.

### 3.18 Memória no meio do traço, contorno da folha e testes com a placa forçada (2026-12-22)

**Memória.** A cópia de trecho, o patch de tinta e a soma da ponta eram criados conforme os carimbos
chegavam; uma recusa no meio fazia os carimbos seguintes sumirem sem aviso. `State::ReserveStroke` cria
tudo antes do primeiro carimbo, no maior tamanho que o traço pode usar; se a placa recusar, o traço
inteiro fica no processador. Prova: `GpuDab`, "memória no meio do traço" (alvos recusados depois de
começar: resultado igual ao do traço normal; falha sem a correção).

**Contorno da folha.** Os ladrilhos riscados cobriam o contorno até soltar. Com a vista pelo processador
o shader o compõe por baixo das camadas (como `DrawPaper`); com a vista pela placa ele é redesenhado
por cima, só nos ladrilhos riscados. Diferença média na borda entre o meio do traço e depois de soltar
(`GpuResidentUi`, teste 6, cinco combinações de vista, zoom e giro): 7 a 28 → 0,3 a 1,6 nível.

**Testes.** `HeavyStrokePresent` e `StrokeWorkerUi` são do caminho do processador e agora tiram
`DRAW_GPU_STAMP` do próprio processo; antes falhavam com a placa forçada.

### 3.19 Camada residente com máscara, recorte, cor e modos de mesclagem (2026-12-22)

Antes só ficava residente a camada Normal sem nada disso e com só camadas Normal acima. Agora
`LayerSandwich` separa o que está acima em passos (normais seguidas viram um; cada modo de mesclagem ou
camada recortada pela riscada é um) e `gpu_stack_shader.hpp` repete a conta de `BlendMath` por pixel.
A pilha só de camadas Normal segue no programa de antes, intocado.

Tela no meio do traço contra a mesma janela recomposta pelo processador (`GpuResidentUi`, teste 7; igual
na RX 9070 XT e na 610M): os 17 modos na camada e acima dela, máscara, recorte, cor e tudo junto, a 100%:
máxima 1 ou 2 níveis; com 50% e 200%, máxima 3; girada, 0,09% dos pixels acima de 6 (borda da folha).

Medido (`stroke_window_probe 4096 6 pilha`: folha 4096², máscara e Multiplicar acima, Óleo Real, vista
pelo processador, RX 9070 XT, uma rodada, `offscreen`), ms por evento:

| Pincel, zoom | Processador | Placa, antes | Placa, residente | Soltar, antes → residente |
|---|---|---|---|---|
| 600 px, 25% | 12,4 | 2,7 | 2,6 | 10,5 → 14,2 |
| 600 px, 100% | 12,9 | 2,3 | 3,8 | 3,5 → 6,7 |
| 1500 px, 25% | 93,8 | 6,3 | 6,8 | 13,4 → 21,8 |
| 1500 px, 100% | 89,8 | 6,5 | 7,1 | 6,5 → 11,4 |
| 5000 px, 25% | 600,8 | 53,1 | 23,1 | 39,2 → 57,6 |
| 5000 px, 100% | 508,6 | 39,1 | 10,8 | 7,9 → 34,1 |

O ganho é do pincel gigante; até 1500 px empata ou perde até 1,5 ms por evento, e soltar custa mais (a
volta dos pixels é uma vez só, no fim). As texturas da pilha para a folha inteira têm de caber no teto de
memória (teste 8); senão o traço fica como antes.

Armadilha ao medir a tela no meio do traço: abrir outra janela (ou soltar) encerra o traço, que ainda
carimba a ponta. A comparação tem de ser na mesma janela.

### 3.20 F64b — o canvas como superfície da placa (2026-12-22)

A vista deixou de voltar para a memória. Desenho e regras em `docs/GPU.md` §5. A opção continua BETA e
desligada de fábrica; desligada, nada é criado.

Medido com `stroke_window_probe 4096 8 placa [superficie]`, Óleo Real, janela Wayland de 1920×1080 num KWin
isolado, RX 9070 XT, build Debug, mediana de três rodadas alternadas. "Volta" é o caminho anterior. ms:

| Caso | evento, volta | evento, superfície | soltar, volta → superfície |
|---|---|---|---|
| 600 px, 25% | 3,7 | 1,5 | 9,1 → 7,1 |
| 600 px, 100% | 2,9 | 1,9 | 4,7 → 5,7 |
| 1500 px, 25% | 7,1 | 3,9 | 32,9 → 31,9 |
| 1500 px, 100% | 6,3 | 3,1 | 9,7 → 15,6 |
| 5000 px, 25% | 20,2 | 16,9 | 76,7 → 77,2 |
| 5000 px, 100% | 11,4 | 10,3 | 49,5 → 55,7 |

- **Soltar em 100% piorou**; causa em §3.21.
- **Arrastar a tela não ganhou** (duas rodadas): 1,6 a 3,1 ms em 25% (volta: 2,0 a 2,8; processador: ~8,6)
  e 1,6 a 2,1 ms em 100% (volta: 1,0 a 1,6; processador: ~1,2).
- A composição da janela pelo Qt não entra nesses números: a sonda espera só o contexto do DRAW.
- Traço pesado no processador: a tela continua recebendo quadros durante o traço (5000 px em 100%: 38
  sem a superfície, 40 com ela).

Conferido: `GpuSurface` (oito vistas; as exatas com até 2 níveis de diferença; traço pela placa e pelo
processador; preto e branco, falta de memória, redimensionar, trocar de janela) em `offscreen` nas duas placas
AMD e em Wayland; foto do programa inteiro no KWin.

Defeito pego pelo teste antes de sair: ladrilho novo no meio do traço aparecia sem a camada riscada (a
criação das texturas trocava a que estava ligada).

### 3.21 Onde vai o tempo ao soltar o traço (2026-12-22)

`stroke_window_probe` passou a dividir o soltar em fim (motor e histórico), tela e placa. Com cronômetros
temporários por dentro, RX 9070 XT, folha 4096², build Debug:

- **A piora da superfície em 100% (F64b) é a repintura:** ~2 ms a mais, em todas as rodadas. Os ladrilhos
  riscados são reenviados à placa; sem superfície, em 100%, a vista é só uma cópia na memória. O resto da
  diferença de §3.20 ficou dentro da variação das rodadas. Gerar ou não os níveis reduzidos das texturas não
  mudou o tempo, então ficou como estava.
- **O maior custo do pincel gigante era do histórico, com ou sem placa:** ~18 ms copiando, um por um, os
  ladrilhos do "refazer" (256 KB cada). A cópia agora vai em paralelo (`AppendCurrentTiles`), a partir de 128
  ladrilhos e com até 4 threads. Os pixels são os mesmos.
- O outro grande custo é a leitura da placa: 15 a 20 ms para 67 MB. Não mudou.

Soltar, com a superfície, mediana de três rodadas alternadas, ms (havia um jogo aberto na máquina):

| Caso | antes | depois |
|---|---|---|
| 600 px, 25% / 100% | 6,2 / 5,6 | 5,2 / 6,1 |
| 1500 px, 25% / 100% | 23,0 / 11,3 | 22,4 / 11,4 |
| 5000 px, 25% | 77,0 | 60,0 |
| 5000 px, 100% | 56,5 | 42,2 |

Tentativa descartada: limite de 8 ladrilhos (o da pincelada em segundo plano) deixava os pincéis de 600 e
1500 px de 5 a 8 ms mais lentos.

### 3.22 Travadas do Óleo Real num Windows com RTX 2060 SUPER (2026-12-23)

Primeiro log de Windows + NVIDIA (build da linha 0.2.27 beta, que ainda se identifica como 0.2.26), folha 9999²:

- **Primeiro Óleo Real:** 331 ms antes de o traço começar, contra ~2 ms nos seguintes. É ali que os programas
  eram compilados (deduzido: o log não separa).
- **5000 px:** motor de 230 a 1500 ms por traço. O ajuste sobre 28 traços dá ~0,77 ms por ladrilho tocado e
  ~0 por carimbo: o custo é mover ladrilhos (cópia do desfazer, envio e volta), não a conta do pincel.
- O resto do traço (~14 ms por carimbo, com a mão e a tela juntas) o log não separa.

Feito:
- **Volta dos pixels por blocos (`TileReadback`):** dois PBOs de até 32 MB em rodízio, só com os trechos
  riscados. Antes ia o retângulo inteiro para um buffer comum (até 400 MB, zerado a cada crescimento e
  nunca devolvido). Se o bloco falhar, os mesmos trechos são lidos direto para os ladrilhos.
- **Programas compilados ao abrir** ou ao ligar a opção (`GpuDabAccelerator::WarmUp`).
- **Log:** "Traço finalizado" diz quanto do motor foi ao soltar, e `[GPU] Programas da pincelada prontos em N ms`.

RX 9070 XT, folha 9999², `offscreen`, build Debug, duas rodadas alternadas, soltar em ms:

| Caso | antes | depois |
|---|---|---|
| 600 px, 10% / 100% | 6,2 / 3,9 | 6,1 / 3,0 |
| 1500 px, 10% / 100% | 35,1 / 24,3 | 20,3 / 7,9 |
| 5000 px, 10% / 100% | 125,4 / 71,1 | 92,0 / 48,2 |

Começo do 1º traço sem o cache de programas do driver (folha 2048²): 31 → 5,7 ms. **O ganho na NVIDIA não foi
medido**; o log novo mostra.

Não feito: reaproveitar entre traços os ladrilhos já enviados. O envio foi 10 a 14 ms dos 5000 px aqui, e exige
que todo escritor de `Tile::Data()` avise a revisão; um esquecido pintaria por cima de pixel velho.

### 3.23 Primeiro traço em folha vazia pela placa (2026-12-23)

Segundo log de Windows + NVIDIA (RTX 5060). O primeiro traço em folha nova custava muito mais que os
seguintes: 2600 px, 1712 ms de motor contra 237 no traço seguinte de área parecida; 5000 px em 9999², 4290 ms
contra 917. Dá ~21 ms **por carimbo** no caso maior. (O "~0 por carimbo" de §3.22 vale para folha já pintada: os
três primeiros traços daquele log tinham ficado fora do ajuste.) O preparo de 372 ms do primeiro traço de todos
repete o de §3.22.

**Causa:** com a camada residente a tinta fica só na placa e a memória dos ladrilhos segue vazia até soltar.
`CollectDabTileWorkItems` perguntava `IsCompletelyTransparent` de cada ladrilho em todo carimbo, e em ladrilho
vazio isso lê os 256 KB (~100 MB por carimbo de 5000 px). A resposta também estava errada: "vazio" era o estado
de antes do traço, e o Desfoque a usa para pular ladrilho.

**Correção:** no traço pela placa, ladrilho que o traço já tocou conta como cheio, sem olhar (`tiles_behind`).
No processador nada muda.

RX 9070 XT, `stroke_window_probe 9999 12 placa vazia`, Óleo Real de 5000 px, duas rodadas alternadas:

| | motor por evento | evento inteiro |
|---|---|---|
| zoom 10% | 12,2 → 2,0 ms | 31,1 → 22,3 ms |
| zoom 100% | 12,0 → 1,9 ms | 22,4 → 13,2 ms |

O ganho na NVIDIA não foi medido. Teste: `GpuDab`, "folha vazia".

### 3.24 Soltar e começo do traço: ladrilhos divididos com o histórico (2026-12-23)

**Medido por dentro (5000 px, folha 9999², zoom de 10%):** soltar custava ~92 ms: 28 na volta dos pixels, 21
copiando o "depois" para o histórico, 11 recompondo e ~31 reenviando para a tela. O começo: 11 enviando ladrilhos
e 5 copiando o "antes".

**O que mudou:**
- O `Commit` guarda o **próprio ladrilho da camada**, dividido (`SparseGrid::SharedTile`), em vez de copiá-lo. Quem
  escreve depois copia antes, como já era no mover, no liquify e ao desfazer. A cópia em paralelo de §3.21 saiu.
- O "antes" (`SparseGrid::SnapshotTile`) é o próprio ladrilho quando ele já é dividido, e aí a cópia vai para a
  camada. Uma cópia por ladrilho no traço, em vez de duas; no gigante são ~200 MB a menos.
- `LayerSession` guarda (dividido) o ladrilho que cada pedaço da textura representa. No traço seguinte, mesmo
  ponteiro = mesmos pixels, e não reenvia. Não depende de número de revisão. Ladrilho podado sempre vai de novo.
- Leitura em grade não-const passou a `std::as_const`: pela versão de escrita ela copiaria à toa, e nos vizinhos do
  Desfoque (laço paralelo) seria corrida de dados. Os usos foram listados pelo compilador (`[[deprecated]]`
  temporário), não por busca de texto.

RX 9070 XT, `stroke_window_probe 9999 12 placa superficie`, mediana, versões alternadas:

| | começo (2º traço por cima) | soltar (2º traço) | soltar (1º, folha vazia) |
|---|---|---|---|
| 600 px, 10% / 100% | 2,8 → 2,3 / 2,0 → 1,2 ms | 4,3 → 2,6 / 3,5 → 1,9 | 4,9 → 3,4 / 4,2 → 2,5 |
| 1500 px | 5,4 → 3,6 / 3,7 → 2,0 | 15,6 → 8,9 / 12,0 → 7,2 | 18,1 → 11,4 / 13,3 → 8,1 |
| 5000 px | 24,2 → 14,5 / 17,2 → 7,5 | 87,5 → 65,3 / 54,5 → 30,2 | 91,5 → 74,6 / 55,5 → 37,5 |

O evento do traço não mudou, nem o começo do primeiro traço. No processador (600 e 1500 px, 7 rodadas) a diferença
ficou no ruído. `HistoryItem::Bytes` segue contando cada lado inteiro: o limite do histórico é o mesmo e a memória
real, menor. Testes: `CanvasRecoveryHistory` (0b) e `GpuDab` ("ladrilhos guardados entre traços").

**O que sobra em soltar com a folha inteira à vista:** volta dos pixels (~28), recompor (~11) e reenviar para a tela
(~26).

### 3.25 Ladrilhos reduzidos na vista pela placa (2026-12-23)

**O problema:** soltar um traço de 5000 px com a folha inteira à vista reenviava ~800 ladrilhos inteiros (256 KB
cada), e em 10% a placa só lê os níveis pequenos da textura.

**O que mudou:** com a escala física em até 50%, `GpuTileTextures::UploadReduced` faz a média de 2×2 no processador
(SSE2, em paralelo) e envia o ladrilho com 1/2 do lado, ou 1/4 a partir de 25%. É a conta dos níveis da placa. Em
100% nada muda. A vista também segura menos memória de vídeo.

**Soltar 5000 px em 10%** (`stroke_window_probe 9999 6 placa superficie repete`, RX 9070 XT, mediana de 3 rodadas
alternadas), e o que custa aproximar o zoom com a folha inteira pintada, em ms:

| redução máxima | soltar | cruzar 12,5% | cruzar 25% | cruzar 50% |
|---|---|---|---|---|
| nenhuma (antes) | 62,7 | ~1 | ~0,5 | ~0,3 |
| 1/2 | 47,0 | 1,0 | 0,6 | 6,2 |
| **1/4 (escolhido)** | **40,7** | 1,1 | 14 | 6,5 |
| 1/8 | 41,6 | 24 | 14 | 6,3 |

- **O preço:** cruzar 25% ou 50% aproximando reenvia o que está à vista, uma vez (de novo só o que for repintado).
- **Sem ganho** em 100%, e nos pincéis de 600 e 1500 px a diferença é de até ~2 ms.
- **Tentativa descartada:** enviar os ladrilhos inteiros em blocos por memória mapeada da placa (dois buffers de
  32 MB). A CPU ganhava ~6 ms e a placa devolvia ~7.
- **Imagem:** ruído com linhas finas, seis escalas, com e sem giro: no máximo 2 níveis de 255 de diferença, nas duas
  placas AMD; e ao aproximar a imagem é idêntica à de antes (`GpuView`).
- `GpuResidentUi` (teste 8): o teto de memória do teste foi de 70 para 55 MB, porque a vista passou a segurar menos
  e a pilha coube em 65.

**O que sobra em soltar:** volta dos pixels (~28) e recompor (~11).

### 3.26 Fila de trabalho da placa com limite (2026-12-27)

Três quedas em Windows com NVIDIA (RTX 5060 e RTX 2060 SUPER), sempre em folha 9999×9999, pincel de
5000 px e camada na placa, no meio do traço e sem registro da tag `Crash` no único log de versão que já o tinha.

- **O que foi medido:** nada limitava o trabalho mandado à placa. Com a camada residente e a vista
  direto na janela (F64b) não há leitura de volta durante o traço, e era ela que segurava a fila
  sem querer. Óleo Real, folha 9999², 251 carimbos de 5000 px na RX 9070 XT: enviados em 108–150 ms, com 285–320 ms de
  trabalho ainda por fazer. Na Radeon 610M (4000², 1500 px, 81 carimbos): 6–21 ms e 359–368 ms.
- **O que mudou:** `Gpu::WorkQueue` (`ui/gpu/gpu_work_queue`) marca a fila a cada 16 Mpx e espera o
  bloco mais antigo quando a placa deve mais de dois. A dívida caiu para 2–4 ms (9070 XT) e 68 ms
  (610M); o traço inteiro ficou no mesmo tempo (470 → 491 ms, 393 → 399 ms; 610M 380 → 376 ms).
- **Ligação com as quedas: suspeita, não provada.** Não se reproduziu aqui (AMD, Linux). Encaixa
  com o Windows reiniciar o driver que parece travado e a NVIDIA encerrar o programa. Espera de mais de
  500 ms num bloco vai para o log como aviso da tag `GPU`.
- **Logs:** cada abertura do DRAW tem o seu `draw.log` (os três anteriores em `.1`, `.2` e `.3`);
  antes só trocava ao passar de 5 MB. Log sem "Encerrando DRAW" no fim = sessão que caiu. O arquivo é aberto sempre em modo de acréscimo, e a
  mensagem fatal do Qt é gravada antes de ele encerrar o programa.
- **Registro de queda:** no Windows cobre agora também a pilha esgotada (uma thread de prontidão
  escreve com a pilha dela) e a corrupção de memória avisada pelo heap; se outro módulo toma o lugar do
  nosso aviso, ele é religado a cada traço pela placa, e o log diz qual foi. O que encerra o processo
  por fora continua sem registro na hora: a abertura seguinte avisa (`ui/common/session_marker`) e
  guarda o log da sessão que caiu em `draw.queda.log`. Cada traço pela placa começa com uma linha de folha,
  pincel e memória de vídeo.
- Testes: `GpuDab` (fila limitada), `LogRotation` e `SessionMarker` (novos) e `CrashLog` (pilha, heap e
  aviso trocado, só no Windows; conferidos no Wine, não num Windows de verdade).

### 3.27 Revisão do código para Windows (2026-12-27)

- **Log:** `Flush` e a thread do log gravavam no mesmo arquivo sem trava. O ThreadSanitizer acusou 5 corridas
  e o teste perdeu linha; com `write_mutex`, nenhuma (`LogRotation`, com quatro threads).
- **Autosave:** a conferência "o snapshot está dentro da pasta" ignora a caixa das letras no Windows.
- **Testes:** o despachante cria `/tmp/DRAW` (num Windows de verdade `\tmp\DRAW` não existia; o Wine escondia
  isso, porque `/tmp` lá é o do Linux). `tests_windows.yml` roda a suíte no Windows do GitHub, à mão.
- **Visual C++:** a exceção sem `catch` é registrada com o motivo. Não compilado com ele aqui.
- **Ordem de saída:** o acelerador do pincel pede o contexto antes de se registrar, como a vista. Era só
  organização: sem isso não havia uso de memória liberada (conferido com `MALLOC_PERTURB_`).
- **Conferido e deixado como está:** pilha esgotada em thread secundária já é registrada (`CrashLog`, no Wine);
  traduzir nomes do Visual C++ não teria efeito, porque o `.exe` dele não leva a tabela de símbolos (precisaria do
  `.pdb`); `test_crash_log` com `std::system` funciona, inclusive com acento no caminho.

### 3.28 Tela a 200%, desligamento e falta de memória (2026-12-27)

- **Tela a 200% com zoom de 50%:** a folha saía no dobro do tamanho. `SnapTranslationToWholePixels` olhava só a
  transformação já somada à escala da tela; 2 × 0,5 dá 1 e ela trocava o zoom por um deslocamento puro. Agora
  exige que a vista também não tenha escala. Prova em `StrokeRepaint` (reprova com o código antigo).
- **Desligar o Windows com desenho aberto:** o DRAW não tratava o aviso e era encerrado; restava o último autosave.
  Agora `StartMain::SaveBeforeSessionEnds` termina o traço, grava a cópia de recuperação e o layout, sem
  perguntar nada, e o Windows mostra o motivo da espera (`ui/common/shutdown_hold`). A abertura seguinte oferece a
  cópia e não acusa queda. Prova em `SessionEnd`; no Wine, com `WM_QUERYENDSESSION`/`WM_ENDSESSION`.
- **Falta de memória no traço:** encerrava o programa (`std::bad_alloc`, reproduzido limitando a memória). Exceção
  não serve ali: sairia de dentro das threads do OpenMP. `core/base/memory_reserve` guarda 256 MB que são soltos
  na falta; o passo termina, o traço é encerrado com o que já pintou, o histórico encolhe e um aviso aparece.
  Se a reserva volta na hora, nada disso acontece. Provas em `MemoryReserve` e `LowMemoryStroke` (só Linux).
- **Thread recusada:** a gravação em segundo plano grava na própria thread em vez de encerrar o programa.
- **Ícone da janela no Linux:** `InstallAppAppearance` informa o ícone (`packaging/draw.png`, embutido) e o nome do
  `.desktop`. Conferido em telas virtuais: no Wayland a janela envia o ícone e o nome `draw`; no X11,
  `_NET_WM_ICON` de 512×512.
- **Ícone novo:** pena e risco de tinta sobre losango, do autor. A fonte é `packaging/icon/draw.svg`; mudou, rodar
  `packaging/icon/generate.sh`, que refaz o ícone do programa, o `.ico` e os favicons.
- **Tema no AppImage:** não salvava, porque a pasta do programa é só leitura. `ThemeStorage::FilePathToSave` usa a
  pasta de dados do usuário quando a do programa não aceita gravação. Prova em `Theme`.
- **Limites:** um passo que peça mais de 256 MB de uma vez ainda pode derrubar; o OpenMP encerra o programa se o
  sistema recusar uma thread dele. No Windows real nada disto foi conferido.

### 3.29 Travada ao soltar a caneta (2026-12-28)

**Relato (Windows, RTX 2060 SUPER):** riscando vai bem; ao soltar, uma travadinha. Um log de outra máquina
(RTX 5060, folha 9999², pincel de 5000 px) mostra 46 a 384 ms "ao soltar". Causa: com a camada residente, todos
os ladrilhos riscados (até ~400 MB) voltavam da placa dentro do evento de soltar, e depois eram recompostos e
reenviados à vista de uma vez.

- **Durante o traço** (`Gpu::TileLanding`): a cada carimbo, os ladrilhos em que o pincel não encosta há 4
  carimbos voltam em blocos de 16 MB, com marca na fila da placa; ninguém espera por ela. Riscar de novo um
  ladrilho já encomendado descarta só aquela volta.
- **Ao soltar** (`CanvasStrokeLanding`, "pouso"): com 64 ladrilhos ou mais por trazer (ou 256 por recompor), o
  último carimbo é dado na hora e o resto volta em passos por um relógio de 2 ms; cada passo recompõe até 48
  ladrilhos. O traço fecha (`CompleteStroke`) quando tudo chegou. Traço menor fecha no próprio soltar, como antes.
- **Quem age antes do fim** (aperto, tecla, roda, fechar, desfazer, salvar, qualquer transação) termina o pouso
  na hora, esperando o que faltar. O salvamento automático já esperava (`StrokeBusy`).

Medido com `stroke_window_probe 9999 <eventos> placa repete` (RX 9070 XT, `offscreen`, uma rodada antes e uma
depois; "parada" = maior espera seguida da janela depois de soltar; antes era o soltar inteiro):

| Pincel, zoom, eventos | parada antes | parada depois | evento antes → depois |
|---|---|---|---|
| 5000 px, 10%, 12 | 54,6 ms | 11,3 ms | 21,3 → 22,4 ms |
| 5000 px, 100%, 12 | 29,2 ms | 5,1 ms | 11,3 → 12,6 ms |
| 5000 px, 10%, 60 | 66,4 ms | 5,8 ms | 5,3 → 5,4 ms |
| 1500 px, 10%, 60 | 28,3 ms | 4,4 ms | 3,4 → 3,5 ms |

O traço de 5000 px com 12 eventos leva ~120 ms para fechar depois de soltar (antes, ~55 ms parado): começar
outro dentro desse tempo ainda espera o que faltar.

No Wine 11.23, a mesma sonda compilada para Windows (Release, plataforma `windows`, RX 9070 XT, tela 1920×1080 num
compositor virtual, versões alternadas, duas rodadas de cada):

| Pincel, zoom, eventos | parada antes | parada depois | evento antes → depois |
|---|---|---|---|
| 5000 px, 10%, 12 | 49,6 e 50,7 ms | 12,8 e 11,9 ms | 22,7 e 23,1 → 23,9 e 23,1 ms |
| 5000 px, 10%, 60 | 62,8 e 54,7 ms | 9,0 e 9,7 ms | 6,3 e 6,1 → 6,2 e 6,6 ms |
| 5000 px, 100%, 12 | 25,6 e 25,3 ms | 3,9 e 3,6 ms | 14,9 e 15,7 → 16,0 e 15,4 ms |
| 1500 px, 10%, 60 | 28,0 e 24,8 ms | 9,2 e 9,7 ms | 4,0 e 4,0 → 4,0 e 4,2 ms |

O Wine usa o driver do Linux (Mesa): mede o DRAW compilado para Windows, não o driver da NVIDIA.

**Windows 11 + RTX 5060 (log de uma pessoa que testa, 2026-12-29, 0.2.27):** 41 traços de 5000 px em folha 9999²,
todos com a camada na placa e sem nenhum aviso ou erro. Nas palavras dela, só o primeiro travou.

| | logs anteriores, mesmo modelo de placa | agora |
|---|---|---|
| ao soltar | 46 a 384 ms parados | pior passo de 5,5 a 19,9 ms |
| primeiro traço, por carimbo (§3.23) | ~21 ms | 8,8 ms (os outros: 2 a 4 na maioria) |
| preparo do primeiro traço | 372 ms | 74 ms |

Depois de mais de 5 s sem pintar o preparo volta a ~45 ms (a devolução por ociosidade, §3.16); em sequência são
~5 ms. Fechar o traço sem interrupção leva ~5 ms; quando a pessoa já encosta de novo, espera o que falta voltar.
Num segundo log do mesmo dia (25 traços, compilação cruzada, Qt 6.12.1) essa espera chegou a 115 ms, depois de um
traço de 1586 ladrilhos; o resto repetiu o primeiro log (pior passo de 17 ms).

Prova: `GpuStrokeLanding`
(documento idêntico ao de quem devolve a cada passo; desfazer, outra transação e outro traço logo ao soltar).

### P0 — Extrair `GpuContext` comum

Criar `Program/src/ui/gpu/gpu_context.{hpp,cpp}`. Mover para lá: criação do contexto 3.3, surface,
`extraFunctions`, constantes GL, `Compile`/`BuildProgram`, `Uniforms`, `MakeTexture`,
`MakeTarget`, quad e a checagem "há OpenGL?". `canvas_gpu_state.cpp` e `gpu_dab_gl.cpp` viram
clientes, mantendo as assinaturas públicas de `RenderViewWithGpu` e `GlHost` se isso reduzir o diff.

- **Verificar:** `nice -n 19 ninja -j4 -C build/Desktop_Debug`; `ctest -R 'GpuView|GpuDab'`; comparar
  as imagens antes/depois com o mesmo cenário (devem ser idênticas).
- **Não fazer junto:** mudar filtro, resolver fallback silencioso ou mexer em preferências.
- **Entregue (2026-12-21):** `Gpu::Context` único com `Shared()` (validade por `qAddPostRoutine`),
  `MakeCurrent` normalizando blend/scissor/pixel store, `Uniforms` comum e `GpuDab` reduzido a
  shaders + dados próprios. `gpu_dab_gl.{hpp,cpp}` removido; `gpu_context.{hpp,cpp}` no CMake.
  **Medido:** build limpo; `GpuView` e `GpuDab` byte a byte iguais ao baseline salvo antes da
  refatoração; suíte completa 69/69 (81,7 s); G3 = 0, G6 = 1, G7 = 1163 (sem crescimento).

### P1 — Unificar settings, status e log

Uma `GpuSettings` lida uma vez ( mantendo `gpu_view` e `gpu_stamp` no `settings.bin` por
compatibilidade de formato), um único ponto de env vars, um `GpuStatus` com backend/motivo e uma
linha de log por decisão. `CanvasPerfMonitor` passa a mostrar o backend ativo.

**Entregue (2026-12-21):** `Gpu::Settings` (`ui/gpu/gpu_status.{hpp,cpp}`) recebe as duas
preferências numa chamada (`Configure`), é o único lugar que lê `DRAW_GPU_VIEW`/`DRAW_GPU_STAMP`
(uma vez por processo) e guarda, por frente, backend e motivo. `CanvasGpuView::IsEnabled` e
`GpuDabAccelerator::IsEnabled` viraram fachadas dele. O log (`[GPU]`) só ganha linha quando a decisão
muda; o HUD mostra backend, os dois motivos e os contadores. Defaults e bytes do `settings.bin`
seguem iguais.

O que cada motivo cobre (cada volta ao processador tem o seu; nenhum é genérico):

| Frente | Motivo | Quem decide |
|---|---|---|
| Vista | `desligada`; `vista em preto e branco`; `papel transparente`; `zoom de 100% ou mais, sem giro` | `WhyNotGpu`/`StaysOnCpu` em `canvas_gpu_view.cpp` |
| Vista | `vista pede X MB e o carimbo segura Y MB, acima do teto único de Z MB da placa`; `OpenGL de mesa indisponível`; `a placa recusou o alvo de desenho`; formato inesperado de imagem ou ladrilho | `GpuState::Refuse` em `canvas_gpu_state.cpp` |
| Carimbo | `desligado`; `simetria ligada`; `dentro de uma sala` | `CanvasStrokeHandler::PrepareStrokeTarget` |
| Carimbo | `pincel fora do acelerador (só o dedo com mistura)`; `recurso do pincel fora do acelerador`; `pintando a máscara`; `transparência travada`; `seleção ativa` | o motor (`WhyNotAccelerated` em `brush_engine_stamp.cpp`) avisa por `DabAccelerator::StrokeDeclined(DabDecline)` |
| Carimbo | `operação fora da thread da interface`; `OpenGL de mesa indisponível`; folha ou ferramenta acima do limite de textura; `a operação pede X MB de memória de vídeo (a vista já segura Y MB), acima do teto único de Z MB da placa`; programas que não compilaram; textura da camada recusada | `Gpu::LayerSession::Begin` (limites da placa) e `GpuDabAccelerator::BeginStroke` (programas) |

Contadores (`Gpu::Status`, última linha do HUD): ladrilhos enviados pela vista e pelo carimbo,
bytes lidos de volta e memória de vídeo que cada frente segura. Backend e motivo ficam atrás de
uma trava e os contadores são atômicos, porque o carimbo recusa o traço de outra thread e registra
o motivo de lá.

Antes desta entrega o estado do carimbo só mudava dentro do `BeginStroke` do acelerador: um traço
recusado pelo motor (caneta, seleção, simetria...) deixava o HUD mostrando "ativo" do traço anterior.

**Medido:** `GpuStatus` (novo, 3 provas) passa; suíte completa e gates no relatório da entrega. A
"falha basal" do `SettingsUi` em `TestLegacyMigration` anotada durante a implementação **não se
reproduziu**: `SettingsUi` passou na linha de base (69/69) tirada antes de qualquer edição do P1.

**Fora do P1 (fica para o P2):** os motivos são texto, não um tipo; `WhyNotAccelerated` ainda
enumera à mão o que o acelerador não faz (D4). O P2 troca isso por `Capabilities` declaradas pelo
backend, e `DabDecline` vira o que sobra depois da negociação.

- **Verificar:** `UserSettings`, `GpuView`, `GpuDab`; round-trip do `settings.bin` intacto.
- **Não fazer junto:** mudar defaults ou o formato do apêndice `DRAWDSP1` (seria classe 4).

### P2 — `RenderBackend` + capacidades

Generalizar `DabAccelerator` sem trazer Qt para o motor. Toda operação pergunta `Capabilities`
antes de começar; ausência = CPU. O filtro `StrokeFitsAccelerator` passa a consultar o backend em vez
de enumerar recursos.

- **Verificar:** suíte `BrushStrokeEngine`, `GpuDab`, todos os goldens; nenhuma imagem muda.
- **Por que antes da F64b:** é o que impede a F64c de virar um terceiro caminho de composição.

**Entregue (2026-12-21), para o carimbo:**

- `brush/dab_capabilities.{hpp,cpp}` (motor, sem Qt): `DabFeature` é a lista de tudo que um traço
  pode exigir de quem faz a conta por pixel (28 itens: modo, espaço de mistura, ponta, textura,
  extras do pincel, alvo e contexto). `StrokeRequirements` calcula o que o traço que vai começar
  usa; `FirstFeatureName` dá o nome do que faltou.
- `DabAccelerator::Capabilities()` é o que o acelerador declara. `BrushEngine::BeginStrokePatches`
  faz `faltam = requisitos & ~capacidades`: vazio → oferece o traço; senão `StrokeDeclined(faltam)`.
  A lista escrita à mão (`WhyNotAccelerated`, `DabDecline`) saiu.
- Simetria e sala viraram requisitos de **contexto** (`MirroredCopies`, `RoomSession`), que a tela
  informa em `SetDabAccelerator(acelerador, contexto)`. A tela não decide mais sozinha: entrega
  sempre o acelerador e o motor negocia. Sobraram dois lugares que decidem o carimbo (motor:
  capacidades; acelerador: limites da placa) e um que decide a vista.
- `GpuDabAccelerator::Capabilities()` declara só o que o `GpuDab` prova: dedo com patch de mistura,
  perceptual, pigmento, tinta própria, ponta customizada, textura, variação por carimbo.
- Motivo no HUD/log: `fora do acelerador: <o que faltou>` (ex.: `pincel no modo Cor`,
  `mistura dentro da ponta`, `seleção ativa`, `simetria ligada`).
- Teste `DabCapabilities` (motor, conjunto `BrushStrokeEngine`), com acelerador de mentira:
  sem nada declarado os 16 pincéis de fábrica ficam no processador com o documento idêntico;
  cada recurso usado vira requisito; o traço só é oferecido quando nada falta; todo item tem nome.

**Como levar um pincel novo para a placa (P5):** implementar no shader, acrescentar o `DabFeature`
em `GpuDabAccelerator::Capabilities()` e uma linha no `GpuDab` que o prove. Sem as três coisas o
traço continua no processador.

**Limite que continua:** `StrokeRequirements` ainda é escrito à mão, mas um campo novo em
`BrushParams` **quebra a compilação** em `CheckBrushParamsInventory` (`dab_capabilities.cpp`): o
compilador obriga a decidir ali se ele vira `DabFeature` (e a prova em `DabCapabilities`/`GpuDab`).
O que mudou é que existe **um** lugar para isso, do lado do motor, e não uma lista de exclusões do
lado de quem acelera.

**Deixado de fora de propósito:** uma interface `RenderBackend` com `Composite` e `Present`. Hoje
não existe segunda implementação de composição nem de vista para caber nela; a assinatura sai junto
com o P3 (vista sem leitura de volta) e o P4 (composição), quando houver código real dos dois lados.

### P3 — F64b (canvas como superfície da GPU)

O canvas passa a ser desenhado diretamente na superfície da placa; sobreposições (contorno,
seleção, cursores, HUD) vão por cima. Fim do `glReadPixels` da vista e da repintura dupla com
filtros diferentes. Mexe na base do `CanvasWidget` e em todo teste que lê a tela — classe 3/4,
precisa de aprovação explícita se algum contrato público mudar.

- **Medir antes/depois:** `view_bench_probe` (ou o probe unificado), mesmos cenários da tabela §1.2,
  mais a janela de verdade (que hoje não está medida).
- **Verificar:** suíte completa + as 10 entradas `.Gpu` + `StrokeRepaint` (que hoje falhava 50%
  quando os filtros divergiam).

### P4 — F64c (composição na placa)

Compor os ladrilhos na placa, com a camada residente. Atenção: I6/G6 — a implementação GPU é o
*mesmo* `Renderer::CompositeRect`, não um segundo compositor. Modos de conta inteira podem ser
exatos; os outros precisam de teste por tolerância registrado.

- **Verificar:** `TileComposite`, `CompositorLayers`, `BlendRowNormal`, `BlendRowModes`, golden.
- **Gate:** nenhum segundo `void Renderer::CompositeRect` (G6 continua com uma linha).

### P5 — Estender carimbo

Ordem sugerida: modo Cor → dedo regular → Pincel/aquarela. Antes disso, resolver o contrato de
pixel: 8 bits + dither idêntico ao do motor, ou 16 bits durante o traço (a sonda mostrou que sem
isso o erro se acumula). Trocar `set<TileKey>` por `map<TileKey, revision>`; habilitar simetria e
sala quando a sincronização estiver provada. Traço em segundo plano continua fora até haver
contexto por thread.

- **Verificar:** ampliar `GpuDab` com os novos pincéis e comparar por tolerância documentada;
  `CoopSymmetry`, `HeavyStrokePresent`, `StrokeWorkerUi` continuam no CPU.

### P6 — Liquify / blend por linha

Começar por `WarpRows` (`liquify_warp.cpp:165-191`): campo linear contíguo, saída por tile, sem
dependência entre pixels. Depois `BlendLayerRow` (`blend_row.hpp:25-47`) como fragment shader por
tile, respeitando a ordem exata das contas float de `BlendMath` (`core/effects/blend_modes.hpp:23-354`).

### P7 — Verificação e documentação

Conferir na janela (borda da folha girada, emendas, linework fino), no Wine e numa máquina com
placa integrada. Atualizar o ROADMAP, `done.md`, contagem de testes em `AGENTS.md`, `.agentes/AGENTS.md`,
`docs/MODULES_AND_TESTING.md` e este arquivo. Escrever o ADR de GPU com as decisões de P3–P5.

---
