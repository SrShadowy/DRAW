# Marcos do DRAW (fases concluídas)

> O que já foi entregue, com as decisões e armadilhas que ainda importam para quem mantém o código.
> O que falta fazer está no [`ROADMAP.md`](ROADMAP.md).
>
> Este é um resumo: diários, logs e medições intermediárias ficaram no repositório antigo (privado).
> Caminhos como `ui/<arquivo>` são os da época; hoje a interface fica em `ui/<assunto>/<arquivo>`.

**Índice:** [fundações (F0–F7)](#fundações) · [Linework e seleção (F8)](#linework-e-seleção) ·
[interface (F9–F16)](#interface-e-organização) · [dedo (F13)](#f13--smudge--dedo) ·
[Coop (F14, F35)](#draw-coop-f14-e-f35) · [pincéis (F17–F21, F26)](#pincéis) ·
[balde (F23)](#f23--balde-inteligente) · [conforto (F28–F30)](#f28f30--conforto) ·
[desempenho](#desempenho) · [testes, Windows e organização](#testes-windows-e-organização)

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

---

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

---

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

### F40 (primeira entrega) — Pincéis por tópico e tags (2026-12-12)
- `BrushPreset` ganhou `tool_category` (sub-ferramenta em que o pincel aparece) e `tags` (até 16,
  32 caracteres cada), gravados no `META` do `.drawbrush`. Arquivo sem os campos lê como **Brush**
  sem tags; ids de armazenamento são estáveis (`pen`, `brush`, `eraser`...), com desconhecido caindo
  em Brush (`core/tool_category.hpp`).
- Builtins separados: Caneta Tinta → Caneta, Aerógrafo → Aerógrafo, Marcador → Lápis, Borrões e
  Desfoque → Borrão, Borracha → Borracha, o resto → Pincel.
- Paleta: busca por nome/tag sem acentos (`brush_palette_filter.cpp`) e filtro por tag
  (`brush_palette_grid.cpp`); a grade mostra só os presets do tópico aberto. Criar nasce no tópico
  visível, importar continua em Pincel, duplicar/excluir acompanham o preset ativo.
- Editor: **Sub-ferramenta** (combo) e **Tags** (vírgula), lidos no `accept()`.
- Selecionar preset muda a paleta/faixa para o tópico dele; a memória B/P/E guarda o preset na
  categoria do tópico. Preset de borracha não vira o "último traço" do E.
- Só UI/preferências: pixels, undo e coop iguais; G3 = 0, G4 vazio, G5 vazio, G6 = 1, G7 sem
  crescimento. Teste: `test_brush_organization`.

### F37 — Aviso de atualização pelas releases do GitHub (2026-12-11)
- Preferência "Verificar atualizações ao abrir" em Preferências → Geral (padrão ligada), guardada num
  apêndice `DRAWUPD1` no fim do `settings.bin`: arquivo sem o apêndice lê o padrão e o leitor antigo
  ignora os bytes extras.
- `UpdateChecker` faz GET assíncrono a `api.github.com/.../releases/latest` 1,2 s depois de a janela
  abrir, com timeout de 10 s; nada bloqueia a UI. O limite anônimo do GitHub (60 req/h por IP) pode
  devolver 403, então há fallback: lê o `Location` do 302 de `github.com/.../releases/latest` (sem
  baixar o HTML) e extrai a tag.
- Comparação numérica por ponto (`0.2.10 > 0.2.9`), ignorando o prefixo `v` e sufixos `-beta`/`+build`.
  Só avisa se a release for maior, num `QMessageBox` não modal com "Baixar" (abre a página da release
  no navegador) e "Depois". Nada é baixado ou executado.
- Preferências → Geral também tem **"Verificar agora"**, que funciona com a opção ao abrir desligada.
  O resultado aparece ao lado do botão ("já está na última versão", "nova versão disponível" ou
  "não foi possível verificar"), e o aviso com "Baixar" continua sendo o mesmo.
- Versão local numa fonte só: `DRAW_APP_VERSION`, gerada de `project(DRAW VERSION ...)` e usada no
  log/`applicationVersion` (`main.cpp`), no "Sobre" e na checagem. `main.cpp` deixou de gravar
  `0.2.18` fixo e de usar `kCoopAppVersion` como versão do app.
- Funções puras (`NormalizeVersion`, `CompareVersions`, `ParseLatestReleaseJson`,
  `ParseTagFromReleaseUrl`) testadas em `UpdateCheck`, sem rede.
- Verificado: 90/90; smoke real com a API em 403 caiu no fallback e leu `v0.2.18` sem avisar (local
  0.2.19). Nenhum pixel, undo ou coop muda; G3 continua 0.
- Limitações: sem cache/ETag nem limite diário — cada consulta (ao abrir ou manual) gasta uma
  requisição, e o fallback gasta outra na página; sem fallback para a lista de `tags` quando não há
  release; não repete a checagem automaticamente durante a sessão. Rodar o build Windows/Wine antes
  de publicar.

---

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

---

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

---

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

### F21a — Catálogo de parâmetros
`brush/brush_param_catalog`: uma declaração por parâmetro (id estável, grupo, faixa, padrão, modos,
formatos). JSON, estado da ferramenta e editor leem dali; o coop continua binário, coberto por teste.
Parâmetro novo no valor padrão = traço idêntico.

### F21b, F21c, F21d — Editor de pincel
- Janela nova com parâmetros gerados do catálogo, busca e restaurar.
- Área de teste usando o `BrushEngine` real; ponta e textura desenháveis (com emenda sem costura).
- **F21b — Prévia fiel**: pressão e inclinação simuladas por sliders para quem usa mouse; a caneta
  usa as reais (`BrushEditor` [11]).
- **F21c — Janela do editor**: duplicar, comparar com o salvo, escolher por pincel quais controles
  aparecem no painel da ferramenta (`tool_panel_hidden`, no JSON) e exportar/importar um pincel num
  arquivo só (`.drawbrush`: mágico + versão, `META` em JSON, `TIP`/`FRAM`/`TEXT` em zlib, gravação
  atômica; leitor em `io/brush_file`, sem Qt). Testes `BrushEditor` [12]/[13] e
  `BrushEditorEngine/BrushFile`. Decisão: visibilidade é **por pincel**, não global.
- **F21d — Da seleção**: copia a cobertura da camada para a ponta ou a cor dentro da seleção para a
  textura (`BrushEditor` [14]).
- O resto do formato `.drawbrush` (um arquivo por pincel, migração do `draw_brushes.json`) é a F21i.

### F21f — Pincel que carrega tinta
A ponta guarda um patch de tinta (o mesmo do dedo) e pinta com ele: pega a cor do canvas sob a ponta,
gasta a carga e recarrega com a cor ativa. `carry_ink` liga, `ink_charge` é a recarga por comprimento
de referência e `persistence` é a retenção — o primeiro carimbo já sai com a cor ativa. Vale para
Color/Pincel/Aquarela; o caminho de antes fica byte a byte quando `carry_ink` está desligado. Nos
espaços Normal/Perceptual/Pigmento usa `SmudgeMixPatch` + `StampMixBatch`; a mistura na ponta
(`smudge_tip_mix`) também vale. Preset novo "Pincel de Tinta".

- Coop: `StrokeBegin` v4 leva `carry_ink`/`ink_charge`, com validação de faixa.
- Custo por carimbo medido com `--bench carry_ink` (40 eventos, dabs contados pelo motor; mediana de
  4 rodadas, ms/dab): 64 px 0,038 → 0,067; 200 px 0,252 → 0,219; 600 px 1,069 → 1,083. O caminho com
  patch paga ~29 µs/dab no pincel pequeno e empata nos grandes (o lote em faixas compensa).
- Limitação: `persistence` não aparece no painel do modo Color (a visibilidade do catálogo é só por
  modo); o preset embutido e o JSON ainda a guardam. Cerdas e tinta molhada ficam para F21g/F21h.

### F21g — Cerdas
A ponta deixa de ser um carimbo único: cada passo vira `bristle_count` sub-carimbos em espiral de
Vogel (determinística), com diâmetro `bristle_width` do pincel. O leque abre com a pressão
(`bristle_spread`) e o conjunto desloca na direção do azimute conforme a inclinação (`bristle_tilt`,
normalizada por um quarto de volta). Cada cerda mantém cor (r,g,b) e carga no traço; a cada passo ela
amostra a tela no **próprio** ponto antes de qualquer escrita do passo (a ordem dos sub-carimbos não
muda o resultado), deposita a carga anterior, retém `persistence` e repõe `ink_charge` da cor ativa.
A amostragem reaproveita `UpdateDabInkDynamics(..., allow_dry=true)`, que também cobre Color quando
`carry_ink` está ligado; o carimbo da cerda dispensa o patch da F21f para não misturar duas vezes.
Vale para Color/Pincel/Aquarela/Marker/Borracha/BinaryPen; dedo e desfoque mantêm o caminho próprio.
Sem cerdas (contagem 0), o traço é bit a bit o de antes (GoldenReplay sem regenerar).

- Parâmetros novos: `bristle_count` (0–32), `bristle_spread`, `bristle_width` e `bristle_tilt`
  (grupo "Cerdas" do catálogo; JSON e editor automáticos). Preset novo "Cerdas".
- Coop: `StrokeBegin` v5 leva os quatro campos, com validação de faixa e contagem inteira.
- Custo medido com `--bench bristles` (40 eventos, 12 cerdas; mediana de 4 rodadas). Por passo do
  traço (o que o usuário sente): 64 px 0,113 → 0,118 ms; 200 px 0,819 → 0,705 ms; 600 px
  2,976 → 4,610 ms. Por sub-carimbo contado pelo motor: 64 px 0,036 → 0,003 ms; 200 px 0,264 →
  0,019 ms; 600 px 1,123 → 0,145 ms. O pincel grande paga ~1,5× por evento (12 sub-carimbos mais o
  sorteio/amostragem por cerda); pequeno e médio ficam na faixa do carimbo único.
- G7: brush 441 → 469 (+28). O crescimento é dado do preset novo (11 valores) e de constantes
  nomeadas de cerda (`kMin/Max/DefaultBristle*`, ângulo áureo, quarto de volta, limites [0,1] e
  metade do diâmetro); não há número anônimo novo no caminho quente. Demais gates:
  G1/G1c/G2/G3/G3b/G4 = 0, G5 vazio, G6 = 1; core/render/io/tools/ui sem crescimento (render +4 =
  preset do bench).
- Limitação: a mistura por cerda em modo molhado ainda usa a dinâmica de uma cor só por sub-carimbo
  (não há patch por cerda); a carga não varia a cor, só a opacidade depositada. A variação de
  carimbo da F17 (scatter/dab_count/jitter) não é multiplicada por cerda, e Fita/Sketch têm
  precedência sobre as cerdas.

### F21g/F21f — Otimização das cerdas e da carga de tinta (2026-12-11)
- **Causa (perf)**: o ladrilho tem 256 px e a área de um carimbo só vira região paralela com 4+
  ladrilhos; uma cerda de 132 px (600 px × largura 0,22) toca 1–4, então os 12 sub-carimbos do passo
  rodavam quase em série, a ~3× o custo por pixel do carimbo único.
- **Correção**: `StampOne` virou `PrepareDab` (estado, contexto, ladrilhos e captura do desfazer) +
  carimbo. As cerdas preparam todos os sub-carimbos e pintam numa região só
  (`BrushTileStamper::StampOrderedBatch`, `brush_tile_stamper_ordered.cpp`): a unidade é o ladrilho
  e, dentro dele, as cerdas seguem a ordem, então cada pixel vê a mesma sequência. "Estava vazio"
  é recalculado quando uma cerda anterior já tocou o ladrilho inteiro (atalho do ladrilho cheio) e a
  borracha pula ladrilho que ficou vazio, como no carimbo a carimbo. Tabelas de queda só para quem
  usa (sem zerar 12 × 32 KB por passo). Desfoque, dedo e mistura perceptual/pigmento seguem no
  carimbo a carimbo. `AccumulateDirtyTiles` foi para `brush_ink_dynamics.cpp` (teto G5).
- **Bit a bit**: teste `Bristles` [8] com 9 hashes (Color, Aquarela, Marker, Borracha, BinaryPen,
  cerda que cobre ladrilho inteiro em tela vazia, textura, alfa travado, borracha larga), tirados do
  caminho carimbo a carimbo e conferidos iguais no lote ordenado.
- **Medição** (`--bench bristles`, Debug, mediana de 8 rodadas, ms por evento; antes = mediana de 4):
  64 px 0,110 → 0,100; 200 px 0,605 → 0,525; 600 px 4,415 → 2,605 (o carimbo único é 2,745).
- **Carga de tinta a 64 px** (0,105 → 0,19–0,205 ms/evento com `carry_ink`): **não melhorou**. O tempo
  está no laço por pixel da mistura (`StampTile_SmudgeMix`/`ApplyMixPixel`) e na atualização do patch.
  Tentativa medida e desfeita: subir os limiares de thread da mistura só no Regular piorou (0,205 →
  0,250). Fica como está: ~0,1 ms a mais por evento.

### F21i — Um `.drawbrush` por pincel
Os pincéis customizados saem do `draw_brushes.json` e ficam em `<config>/brushes/<id>.drawbrush` (o
codec da F21c: META em JSON, máscaras em zlib), mais `palette_order.json` com a ordem da paleta. Ponta,
quadros e textura vão **dentro** do arquivo: o pincel não depende mais de PNG por caminho absoluto.
`io/brush_store` (sem Qt) e `io/brush_manager_disk.cpp` (o disco do `BrushManager` fica em io/, porque
brush/ não inclui io/).

- Gravação: cada pincel é montado em memória e só regravado se os bytes mudaram, de forma atômica
  (`AtomicFileWriter`, com `.bak`); depois a ordem; por último os removidos (arquivo e `.bak`). Falha
  parcial não apaga nada; queda em qualquer passo deixa o armazenamento legível.
- Leitura: na ordem; arquivo fora da ordem entra no fim, por nome; entrada da ordem com pasta ou `..`
  é ignorada. Arquivo ilegível é lido do `.bak`; sem cura vira `.corrupt` (fica guardado, fora da
  paleta, e não é apagado na gravação seguinte).
- Migração na 1ª abertura: lê o JSON antigo (com os PNGs), grava o armazenamento e renomeia o JSON
  para `draw_brushes.json.bak`. JSON ilegível = nada é renomeado e ele continua valendo.
- `SaveToDisk/LoadFromDisk` com caminho explícito continuam no JSON de antes (testes e exportação).
- Teste `BrushEditorEngine/BrushStore` (ida e volta bit a bit, regravação só do que mudou, remoção,
  truncado, `.bak`, queda simulada, ordem maliciosa, migração com PNG e JSON ilegível). Conferido
  numa **cópia** do `draw_brushes.json` real (12 pincéis, 7 pontas, 2 texturas, 7 quadros): todos
  os valores e máscaras iguais; a 2ª abertura não regrava nenhum arquivo.
- Limitação: editor e importação ainda gravam PNG em `tips/`/`textures/` (os testes do editor contam
  com isso); esses PNGs não são mais lidos depois da migração. O "pincel procedural guarda só a
  receita" (opcional no plano) não foi feito.
- **Pacote `.drawbrushes`** (2026-12-11, `io/brush_pack`): cabeçalho (mágico, versão, pincéis, bytes
  descomprimidos) e **um** fluxo zlib nível 9; dentro, cada pincel é um `.drawbrush` inteiro com as
  máscaras sem compressão (o fluxo de fora comprime metas e máscaras juntas). Tetos: 1024 pincéis,
  256 MB descomprimidos (bomba zip), 128 MB de arquivo. Entrada ruim é pulada e as outras abrem.
  Importar aceita `.drawbrushes` (cada pincel com id novo, como o `.drawbrush`); o menu da paleta
  ganhou "Exportar Pincéis Personalizados" (`ui/brush/brush_export`, que também levou o exportar de
  um pincel para fora da paleta, teto G5). `ParseBrushFileBytes` lê o `.drawbrush` da memória.
  **Medição** (tamanho): os 12 pincéis reais do usuário (cópia só lida) 17 797 B em `.drawbrush` →
  1 156 B no pacote; 10 pincéis com ponta macia de 128 px 132 KB → 95 KB, de 512 px 1,35 MB →
  1,24 MB; ponta granulada quase não comprime (1,95 → 1,95 MB). A alternativa (máscaras já
  comprimidas dentro) foi medida e perde com pontas grandes (128 px: 116 KB). Gravar 0,3 ms e ler
  0,1 ms para os 12. Teste `BrushEditorEngine/BrushPack`.
  Limitação: a janela do zlib é 32 KB, então a mesma ponta grande repetida em vários pincéis não é
  deduplicada; exportar é "todos os personalizados" (sem escolher quais).

### F21h — Tinta molhada entre traços (2026-12-11)
Desenho no [ADR 002](adr/002-tinta-molhada.md) (§6 traz o que mudou em relação ao proposto). A tinta
de um traço continua molhada nos traços seguintes e seca por contagem de traços ou pela ação "Secar".

- **Plano de umidade** por camada (`Layer::WetGrid`, ladrilhos `Color32`): `a` = quantidade, `rgb` =
  `dry_at` em 24 bits (`core/wet_paint.hpp`). Relógio do documento `Canvas::WetClock`, +1 por traço
  (`BrushEngine::EndStroke`), nunca recua. Nos últimos 4 traços a umidade cai linearmente.
- **Pincel**: `wet_paint`, `wet_strokes` (1–64, padrão 8) e `dry_pickup` (0–1, padrão 1) no catálogo
  (JSON, editor, coop), nos modos que pegam tinta (Color, Brush, Aquarela). Depósito em
  `brush/brush_wet_paint.cpp`; a pega pesa pela umidade na dinâmica de uma cor, no começo do traço e
  no patch da F21f (fino e grosso). Desligado = traço de antes (goldens sem regenerar).
- **Desfazer**: `DocumentTransaction` captura o plano no primeiro toque; `HistoryItem` leva
  `old/new_wet_tiles` (contados em `Bytes()`); `Rollback`, recorte, mover e `Clone` levam o plano.
- **Arquivo**: apêndice `DRAW_WET_1` depois de um apêndice Linework (vazio, se preciso), só quando há
  tinta molhada; ladrilhos já secos não vão. O codificador de ladrilho saiu para `draw_io_tiles.cpp`.
  **Leitor antigo**: o `draw_io.cpp` do HEAD anterior, compilado à parte, abriu os arquivos novos
  (com e sem Linework) com status OK, cor certa e seco.
- **Coop v6**: parâmetros no `StrokeBegin`, relógio no `Commit`, ladrilho de umidade em todo
  `CommitTile`; a réplica aplica e adota o relógio. O convidado não grava umidade nem anda o relógio
  (`SetWetStateFromHost`). Teste `CoopDocument` [1b]: cor, umidade e relógio iguais em todos.
- **Secar Tinta da Camada / de Todas** no menu de contexto da camada (`core/wet_paint_dry`), um passo
  do desfazer; fora de sala.
- **Teste** `WetPaint` (9 casos: célula, desligado, desfazer/refazer, cancelar, pega molhada × seca,
  `dry_pickup` 1 = desligado, mover/copiar, `.draw` ida e volta e cauda estranha, secar).
- **Medição** (programa à parte ligado ao `draw_engine`, traço de 120 pontos sobre tinta molhada,
  `dry_pickup` 0,5, ms por carimbo, melhor de 3, duas rodadas):

  | Tamanho | Pincel desligado → ligado | Patch desligado → ligado |
  |---|---|---|
  | 64 px | 0,047 → 0,054–0,055 | 0,027–0,035 → 0,040–0,045 |
  | 200 px | 0,38–0,40 → 0,44 | 0,18 → 0,26–0,27 |
  | 600 px | 1,13–1,18 → 1,31–1,43 | 1,19–1,21 → 1,48–1,61 |

  Antes dos ajustes o ligado custava até 2× (600 px: 2,20 pincel, 2,17 patch). Três ajustes
  medidos: depósito em paralelo por ladrilho a partir de 8 ladrilhos (com o limite 4 do carimbo de
  cor, 200 px piorava: 0,34 contra 0,27 em série); célula que já tem o máximo do carimbo é pulada;
  com `dry_pickup` 1 o plano nem é lido. **Caminho desligado sem regressão**: `--bench bristles` e
  `--bench carry_ink` iguais aos de antes dentro do ruído (carry 64 px: 0,105 contra 0,100–0,105).
- **Memória**: um ladrilho de umidade por ladrilho tocado. Traço de 200 px atravessando 2048 px: 16 +
  16 ladrilhos; desfazer 4,0 → 8,0 MB.
- **Faixas em 8 bits** (50 passadas de um pincel que só arrasta, densidade 0,3, sobre degradê):
  com `dry_pickup` 1 é igual ao desligado (pincel 244 níveis, maior salto 3; patch 380 níveis, salto
  5). Com 0,2 os níveis caem (157 e 13) porque o degradê de baixo está seco e o pincel pega pouco
  dele: deposita a própria cor lisa. É o comportamento pedido, não quantização (o maior salto do
  pincel foi 2). O dither não foi necessário.
- Limitações: no coop, desfazer não devolve a umidade (todos concordam; ver ADR §6). A fita tem
  caminho próprio e não grava umidade (carimbo, cerdas e ligações gravam); o dedo não usa a tinta
  molhada (modo fora da F21f). O relógio também anda em traço com a tinta desligada (é a contagem de
  traços do documento) e no traço refeito pelo autoforma (F26), que seca um passo a mais.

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

---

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

Limites: referência oculta não conta; a varinha não tem borda suave; no laço não vale fechar vãos.

---

## F28–F30 — Conforto

- **F28 — Ver em preto e branco** (`Ctrl+Shift+K`): filtro só na apresentação (I7); não muda pixels,
  arquivo nem conta-gotas.
- **F29 — Janela de referência**: imagem com zoom, giro e conta-gotas, sem tocar no documento.
- **F30 — Cores recentes e paleta de imagem** (`DRAWPLT1`). Arrastar com Alt só registra a cor final.

Junto vieram vários diálogos e a janela principal em Qt Designer (`.ui`), e o `startmain.cpp` dividido
por assunto. Em `.ui`, o QSS do tema usa o nome `cancelBtn`, atribuído no código.

---

## Desempenho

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
- Medido e não aplicado: patch reduzido no Óleo Real (ficou mais lento), LTO (sem ganho), remover
  ladrilho vazio no meio do traço (há leitores a auditar).

---

## Testes, Windows e organização

- **Testes em grupos**: 3 executáveis (`test_suite_ui`, `net`, `engine`), cada teste ainda uma entrada
  do CTest em processo próprio; pequenos se juntam com `draw_suite_group`. Build Debug: 9,6 → 1,8 GB.
- **Testes mais rápidos**: esperar pela condição, não por tempo fixo; comparar documentos com
  `canvas_pixel_hash.hpp`; testar encerramento sem rodar o laço de eventos.
- **Pacote Windows e antivírus**: o `.exe` ganhou ícone, `VERSIONINFO` e perdeu símbolos de debug;
  assinar o executável é o que resolve de vez.
- **Organização**: formulários em `src/ui/forms/`, janela principal em `src/ui/main_window/`, e
  `src/ui` dividida por assunto. `Program/devtools/` é local, fora do git.

---

## F53 — Contorno de traço e de grupo

Pedido em 2026-12-15: o "efeito borda" do Clip Studio/Photoshop, em duas formas independentes.

- **Base comum**: `core/border_effect.hpp` — `BorderEffect` (ligado, cor própria, largura em px,
  dureza, opacidade). A mesma conta (`AlphaAt`) governa a queda da borda no pincel e no compositor.
  Tudo desligado por padrão: sem escolha, traço e composição são bit a bit o de antes.
- **Pincel**: opção no editor (`brush_param_catalog`, grupo "Contorno do Traço"), salva no preset
  e enviada no coop (protocolo 7). O motor estampa a borda ANTES da tinta e a recorta pela cobertura
  do próprio traço (`brush_engine_border.cpp`), então o contorno envolve a união dos carimbos em vez
  de aparecer dentro dela. Cerdas e pintura na máscara ficam de fora nesta primeira versão.
- **Grupo**: `Layer::Border()` é um efeito vivo; o compositor isola a pasta (`AddOutlinedFolderRef`),
  compõe o conteúdo com margem, aplica a transformada de distância de `render/group_outline.cpp` e
  cola o resultado na pilha. Nenhum pixel da camada é mudado; a assinatura de revisão inclui as
  filhas, para pintar dentro do grupo invalidar o cache de projeção.
- **Persistência e edição**: apêndice `DRAW_BORDER_1` no `.draw` (apêndices vazios de Linework e
  umidade quando o documento não tem nenhum), um passo de desfazer por pasta, e estado/edits do
  coop (`kEditBorder`) com a cor e todas as configurações.
- Testes: `BorderStroke`, `GroupBorder` e `CoopBorder` nos conjuntos `BrushStrokeEngine`,
  `LayersEngine` e `CoopModel`. CTest 49/49; G3 = 0.

### Contorno de pasta: borda redonda e certa ao riscar (2026-12-15)

Relato do usuário (prints): o contorno de grupo saía serrilhado, com fresta clara entre o traço e
a borda, e ao riscar ficava "reto", cortado; só ao aplicar o efeito ficava suave.

**Causas e conserto:**
- Distância chamfer 3×3 (octógono) e silhueta em `alpha >= 8` → `render/group_outline.cpp` usa a
  distância euclidiana exata (Felzenszwalb, separável), silhueta em meia cobertura, a borda passa por
  baixo da franja semitransparente do traço e a saída tem 1 px de antisserrilhado. `AlphaAt` (a conta
  da borda do pincel) não mudou.
- Ao riscar, só o trecho carimbado era recomposto: a borda até largura + 2 px em volta ficava velha.
  `PendingDirtyTiles::Grow` cresce o trecho sujo por `CanvasOutlineReachPx` (maior alcance entre as
  pastas visíveis com contorno; 0 sem nenhuma, então nada muda para quem não usa o efeito) e marca
  os ladrilhos vizinhos; recompor tudo inclui os ladrilhos vizinhos sem conteúdo próprio.

**Gate:** `GroupOutlineRepaint` (falha sem o conserto: a tela após o traço difere de recompor tudo);
`GroupBorder` e `StrokeRepaint` sem mudança; 51/51. **Custo não medido:** a transformada exata por
ladrilho com contorno durante o traço (só com contorno ligado).

**Contorno em camada comum (2026-12-15, pedido do usuário):** o efeito deixou de ser só de pasta.
`Renderer::AddOutlinedRef` (era `AddOutlinedFolderRef`) contorna uma camada usando ela mesma como
conteúdo (sem modo e opacidade; esses vão na referência sintética, por cima da borda); camada
contornada dentro de pasta contornada é contornada primeiro. A barra de propriedades e
`LayerBatchActions::ApplyBorder` aceitam qualquer camada; `.draw`, coop e histórico já eram por
camada. **Gate:** `GroupBorder` testes 5 e 6 (camada na raiz igual a dentro de pasta sem efeito,
opacidade por cima, pasta por fora da camada).

---

## F38 — Visibilidade em grupos aninhados

Bug relatado em 2026-12-11: ocultar o grupo de cima não ocultava os grupos e camadas dentro dele.
Entregue em 2026-12-13.

- `core/layer_tree.*`: `ResolveEffectiveLayerState` sobe por `ParentFolderId()` até a raiz, com teto
  de `kMaxFolderDepth` e sem repetir pasta (um ciclo não trava e cada pasta conta uma vez).
- Usado em `Renderer::ResolveTileLayers` (uma vez por camada, fora do laço de pixel), em
  `CollectVisibleActiveTiles` e em `Canvas::SampleCompositedPixel` (o conta-gotas ignorava grupos
  por inteiro).
- **Decisão: a opacidade é o produto da cadeia inteira.** Antes só a pasta-mãe direta contava. Com
  um nível só o resultado é o mesmo, bit a bit; com grupo dentro de grupo e opacidade abaixo de
  100% no de cima, a imagem mudou (fica como a árvore diz).
- Nenhum campo novo no `.draw`, no `.sai2` nem no coop: a visibilidade efetiva é derivada da árvore.
- Testes: `LayerTree` (compositor, conta-gotas, ciclo) e `GroupGesturesUi` [1] (tela). Passam também
  no Windows/Wine (suíte inteira em 2026-12-14).
- Em aberto, nas pendências do roadmap: sessão de coop com grupo aninhado; pintar em camada de
  grupo oculto segue permitido.

---

## F47 — Digitar o tamanho do pincel [ENTREGUE em 2026-12-13]

Pedido do usuário em 2026-12-12: "ao invez de apenas sliders verificar a possibilidade de escrever o
tamanho do pincel manualmente". Peso P. Só interface e preferência: não muda pixels (I8) nem o undo.

Objetivo: digitar o tamanho em px no painel de ferramentas (e onde o mesmo controle aparecer),
mantendo slider, presets e atalhos sincronizados.

**Ponto de partida** (conferido no código em 2026-12-12):
- O tamanho no painel é uma linha de `BuildSliderRow` com título, um `QLabel` de valor (largura fixa
  46) e um `QSlider` de 0 a 1000 (`ui/tool_panels/tool_panel_sections.cpp:69-110`,
  `tool_panel_widget.cpp:111-117`). O valor é logarítmico: 0,5 a 5000 px (`SliderToBrushSize`/
  `BrushSizeToSlider`, `tool_panel_widget.cpp:203-213`).
- O `QLabel` só mostra o número; não aceita digitação. Presets (`OnSizePresetClicked`), slider
  (`OnSizeChanged`) e teclado (`CanvasKeyHandler::StepBrushSize`) já convergem para `params_.size` e
  `PersistActiveParams()` — o campo novo deve entrar no mesmo caminho.
- No editor de pincel o mesmo parâmetro já tem slider **e** `QDoubleSpinBox`
  (`ui/brush/brush_param_form.cpp:111-128`); o padrão pode ser reusado no painel.
- O `BrushMaskPanel` também tem `QSpinBox` de tamanho (`ui/forms/brush_mask_panel.ui:65`), mas é a
  máscara do pincel, não o tamanho do traço.

**Sub-fases:**
- [x] **F47a — Campo no painel.** Trocar o `QLabel` do tamanho por um `QDoubleSpinBox` (ou
  acrescentar um ao lado) com faixa 0,5–5000, uma casa decimal abaixo de 10 e inteiro acima; Enter
  e perda de foco aplicam; valor inválido volta ao atual; fora da faixa, limita.
- [x] **F47b — Sincronizar tudo.** Slider (mapeamento log), presets, `[`/`]`, roda/gestos e troca de
  preset atualizam o campo; digitar atualiza slider, rótulo e `params_.size` uma vez só (sem eco).
- [x] **F47c — Onde mais aparecer.** Conferir o painel compacto, o modo imersivo e o editor de
  pincel; nenhum caminho duplica a fonte de verdade.

**Entregue em 2026-12-13 (F47a e F47b), a pedido do usuário** ("deixa os sliders igual aos de
RGB, dá para escrever o número; a caixa um pouco maior, principalmente pelo tamanho"):
- `SliderValueEdit` (`ui/tool_panels/slider_value_edit.*`): caixa de 58 px no lugar do rótulo de
  46 px. Enter ou sair da caixa aplica; Esc, vazio ou inválido volta ao valor de antes; letras não
  entram; depois de aplicar o foco sai da caixa, para os atalhos do teclado voltarem a valer.
- Vale em **todas** as linhas de `ToolPanelSections::BuildSliderRow`, não só no tamanho: sliders
  do pincel, tinta própria do dedo, balde/varinha e espessura do Linework. Nelas o número digitado
  é o valor do slider, arredondado e limitado à faixa.
- O tamanho é digitado em px (`ToolPanelWidget::OnSizeTyped`, `tool_panel_size_input.cpp`), com
  vírgula ou ponto, limitado a `kMinBrushSizePx`–`kMaxBrushSizePx` e na mesma grade do slider (uma
  casa decimal abaixo de 10, inteiro a partir daí). Entra pelo caminho dos botões de tamanho: um
  `paramsChanged`, sem eco do slider.
- Teste `BrushValueTyping` (teclado, duas larguras de painel). CTest 102/102; G7 da `ui` sem
  crescimento (1142 antes e depois).
- **F47c conferida em 2026-12-13, sem mudança de código:** o tamanho do pincel só aparece no
  painel de ferramentas (caixa nova) e no editor de pincel, onde todo parâmetro numérico já tem
  slider e `QDoubleSpinBox` (`ui/brush/brush_param_form.cpp`). A faixa de ferramentas só tem os
  botões das ferramentas e o modo imersivo só esconde painéis: nenhum dos dois mostra o tamanho.
- **Não conferido:** também não
  testado com o app aberto nem no Windows/Wine.

**Gate de saída:**
- Digitar `20` + Enter e `2,5` + Enter resulta exatamente nesses tamanhos; slider e traço acompanham.
- Texto inválido, vazio ou fora da faixa não deixa o estado inconsistente; trocar de pincel
  recarrega o valor certo.
- Teste de UI por eventos de teclado/mouse, em duas larguras do painel; GoldenReplay sem regenerar.

---

## F49 — Curva de pressão global da caneta [ENTREGUE em 2026-12-14]

**Entregue (2026-12-14).** Decisões tomadas pelo agente (o usuário escolheu a frente sem pedir outra
coisa): **uma curva só**, para todas as mesas (o Qt não identifica a mesa do mesmo jeito no Windows
Ink, no WinTab e no Wine), com **até 8 pontos**, o mesmo modelo e o mesmo editor dos sensores do
pincel (`EvaluateCurve`, `BrushCurveEditor`), pontas presas em x = 0 e x = 1.
- Modelo em `brush/pressure_curve.*` (sem Qt): fábrica = reta y = x, que devolve a pressão
  **sem conta nenhuma** (bit a bit); presets Suave e Firme em porcentagens inteiras (G7 não sobe).
- Aplicada em `CanvasPointerHandler` só nos eventos de mesa, no valor que vai para
  `ProcessStrokeInput` (e no nó do Linework); "caneta encostada" segue sendo a pressão crua > 0,
  então uma curva que leve o começo a zero não corta o traço. Mouse não passa pela curva. O
  airbrush parado repete o último ponto já ajustado (não aplica duas vezes).
- Persistência: anexo próprio `DRAWPRS1` no fim do `settings.bin`, depois dos recentes (que
  ganharam `ChunkBytes`); fábrica não escreve nada; CRC errado ou curva inválida = fábrica, sem
  mexer no resto. Mora em `InputSettings::pressure_curve` para chegar ao canvas pelo mesmo caminho
  das teclas; tabela de teclas inválida não apaga a curva.
- Preferências → Pressão da caneta (`ui/preferences/pressure_preferences_page.*` e
  `pressure_test_pad.*`): editor, Linear/Suave/Firme e campo de teste com as duas pressões.
- Gate: GoldenReplay passa sem regenerar; teste `PressureCurveUi` (janela real: com uma curva
  plana em 30%, apertar a 90% pinta igual a apertar a 30%; mouse igual com e sem curva; ida e
  volta e corrupção do anexo; página); G3 = 0; G5 sem arquivo novo acima de 400; G7 igual ao
  HEAD. `WorkspaceProfilesUi` e `ThemeEditor` passaram a contar 7 abas nas Preferências.
- **Não conferido:** numa mesa de verdade (os testes mandam eventos de caneta sintéticos) e no
  coop com duas máquinas (o coop recebe o `StrokePoint` pronto, como a régua da F41).

**Ponto de partida** (conferido no código em 2026-12-12):
- A pressão chega em `CanvasPointerHandler::HandleTabletEvent` (`ev.pressure = event->pressure()`,
  `ui/canvas/canvas_pointer_handler.cpp:313`) e vira `StrokePoint` em
  `CanvasStrokeHandler::ProcessStrokeInput` (`ui/canvas/canvas_stroke_handler.cpp:210`), o mesmo
  ponto único onde a régua (F41) encaixa o traço.
- Só existe curva **por pincel** (sensores do editor, F21); não há ajuste geral da mesa. Busca por
  `pressure_curve`/`PressureCurve`/"calibra" em `src/`: nada.
- A página Preferências → Teclas e caneta (`ui/preferences/input_preferences_page.*`) e o anexo
  de entrada do `settings.bin` (`io/user_settings_input_io.*`, v2) são o lugar natural.

**Entrega:** uma curva (poucos pontos, ou "suave ↔ dura" num controle só) aplicada à pressão antes
do `StrokePoint`, com um campo de teste na própria página. **Gate:** curva de fábrica = mesmos
pixels de hoje (GoldenReplay sem regenerar); curva alterada muda o traço igual no replay e nos dois
lados do coop (o ponto já sai ajustado); persiste entre aberturas; G3 = 0. **Decidir antes:** curva
por mesa/dispositivo ou uma só; quantos pontos.

---

## F50 — Abrir recente [ENTREGUE em 2026-12-13]

**Entregue:** submenu "Abrir recente" no menu Arquivo, logo depois de Abrir
(`ui/main_window/recent_files_menu.*`), com os últimos **10** caminhos e "Limpar lista". A lista
fica no apêndice `DRAWREC1` do `settings.bin` (`io/user_settings_recent_io.*`), o mais recente em
cima e sem repetição. Abrir (menu, arrastar ou o próprio submenu), Salvar como e Importar imagem
alimentam a lista. Arquivo que não está mais no lugar sai da lista com um aviso, sem tentar abrir.
"Restaurar padrões" não apaga a lista (é histórico do usuário, como as cores recentes).
**Decidido:** 10 itens; documento recebido de sala do coop não entra (não tem arquivo).
**Não coberto por teste:** o Salvar como (abre diálogo do sistema); usa a mesma chamada dos outros.
Teste `RecentFilesUi`.

**Ponto de partida:** o menu Arquivo tem Novo, Abrir, Importar imagem, Salvar, Salvar como,
Exportar, Fechar aba e Sair (`ui/forms/*.ui`); não há lista de recentes nem nada com esse nome em
`src/`. Abrir passa por `StartMain::OnOpenFile` e pelo `DocumentController`.

**Entrega:** submenu "Abrir recente" com os últimos N caminhos e "Limpar lista". **Gate:** abrir,
salvar como e importar atualizam a lista; arquivo apagado ou movido some da lista com aviso, sem
travar; a lista persiste (anexo próprio no `settings.bin`, no padrão dos anexos F23b/F26/F37);
teste de UI. **Decidir antes:** quantos itens; se documentos de sala do coop entram.

---

## F62 — Painéis do pincel separados [ENTREGUE em 2026-12-15]

Pedido do usuário em 2026-12-15 (imagem com linhas verdes): separar o painel Ferramentas em grupos
que dá para esconder, mover, pôr em abas, soltar e redimensionar, "como janelinhas".

**Entregue:**
- O painel Ferramentas virou quatro painéis (`QDockWidget`) e uma barra: **Ferramentas** (lista de
  pincéis, que estica com o painel), **Estabilizador** (com os tamanhos rápidos), **Básico** (tamanho,
  tam. mínimo, densidade, dens. mínima, dureza; nas outras ferramentas, as opções delas) e **Mais**
  (espaçamento, ângulo, mistura, diluição, persistência e o modo de mistura). Os ícones das
  ferramentas foram para a barra vertical "Ícones das ferramentas" (`ToolBarTools`), da altura da
  janela, que vai para a esquerda ou a direita, solta ou fecha.
- Ferramenta sem opções num painel: o painel fica no lugar com "Sem opções de pincel para esta
  ferramenta." (dentro do painel Ferramentas, como nos testes que montam só o `ToolPanelWidget`, a
  parte some como antes).
- Visualização → Painéis: liga/desliga cada painel e a barra, e "Arrumar painéis como de fábrica".
- Abrir sem layout salvo: Ferramentas, Estabilizador e Básico com a altura do conteúdo, o Mais com
  o resto. Layout salvo antes desta versão abre com os painéis novos no lugar de fábrica.
- O arranjo é o `saveState()` de sempre: vai no `draw_layout.bin` e nos perfis; o TAB esconde e
  devolve os painéis novos como os outros.
- Código: `tool_panels/tool_panel_page.*` (a parte e a área com rolagem que pede a altura do
  conteúdo), `tool_panels/tool_panel_parts.cpp` (montagem e `DetachPart`), docks no `startmain.ui`
  e em `WindowLayoutBuilder::SetupBrushPartDocks`/`ApplyFactoryDockHeights`.

**Gate:** `ToolPanelDocksUi` (fábrica, aviso, controles ligados ao pincel, abas, menu, arranjo de
fábrica, TAB, reabrir o programa e layout antigo); `UiInteractions` (janela cabe em 600 px de
altura mínima) sem afrouxar; 50/50; G3 = 0, G5 sem arquivo novo acima de 400, G7 igual ao HEAD
(ui 1065). **Não verificado:** no Windows/Wine e com tema diferente do padrão.

---

## Desempenho e testes (dezembro de 2026)

O que ficou em aberto destas rodadas está nas pendências do [`ROADMAP.md`](ROADMAP.md).

### Linha de base de desempenho (medida em 2026-12-13)

Para comparar antes de qualquer otimização. **Build:** `build/Desktop_Debug` (`-g -O3
-march=x86-64-v2`, o mesmo das medições anteriores). **Máquina:** Ryzen 9 7900 (24 threads), com
outros programas abertos (carga média 5,3). **Método:** `DRAW --bench <cenário>`, um por vez,
mediana de 5 rodadas (3 nos cenários de 8000²); a coluna "faixa" é o menor e o maior p50 entre as
rodadas. Tempos em ms **por evento da caneta**.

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

Outros tempos da mesma data: a suíte (108 testes, `ctest -j2`) leva 24,9 s, com os mais longos
entre 2,2 e 2,6 s (`SymmetryUi`, `CoopE2EUi`, `GuideUi`, `CoopResume`); abrir a janela principal
com os pincéis de fábrica leva 65 ms na primeira vez e ~21 ms nas seguintes, mais ~11 ms para
mostrar e pintar.

**Leitura:** fora do orçamento de um evento de caneta (5 a 8 ms) só ficam os pincéis de 5000 px
(`huge`, `smudge`, `smudge_pigment`). Contra os números de `bristles` e `carry_ink` anotados no
`done.md`, nada piorou além do ruído. **Não medido:** perfil por função (o `perf` precisa de
`kernel.perf_event_paranoid` ≤ 1 nesta máquina) e o antes/depois da F38 no compositor.

### Pincel gigante: primeira rodada de otimização (2026-12-13)

Alvo: `--bench huge` (8000², 12 camadas, pincel de 5000 px). Sem `perf` (bloqueado nesta
máquina), a divisão do tempo saiu de cronômetros temporários no motor, já retirados: do tempo do
carimbo, **82% era o laço de mistura por pixel** (metade no miolo, metade na borda esfumada) e
**17% era memória numa thread só** (alocar 507 ladrilhos novos a 82 µs e copiar 173 para o desfazer
a 106 µs).

Feito, sem mudar nenhum byte do resultado:
- **Miolo do carimbo** (`brush/brush_tile_stamper_interior.cpp`): a mistura foi separada no que
  depende só do alfa de destino (tabela de 255 entradas por ladrilho), no que depende da cor de
  destino (tabela de 256 cores recentes, por hash) e no dither (por pixel). O tempo de CPU do miolo
  caiu de 2557 para ~1100 ms no cenário.
- **Memória do carimbo grande** (`brush/brush_ink_dynamics.cpp`, `SparseGrid::InsertTile`): a
  partir de 64 ladrilhos, as cópias para o desfazer e as alocações ficam para depois do laço e
  são feitas em paralelo; abaixo disso, tudo segue na hora como antes.
- **`alfa / 255` tabelado** em `BlendColorPixel` (a mesma divisão, fora do laço).

| Cenário | Antes (p50) | Depois (p50) | Variação |
|---|---|---|---|
| `huge`, carimbo | 37,6 ms | 32,1 ms | −15% |
| `huge`, composição | 12,6 ms | 12,2 ms | ruído |
| `smudge_pigment` (um carimbo) | 55,1 ms | 39,5 ms | −28% |
| `smudge` (um carimbo) | 27,8 ms | 25,7 ms | −8% |
| `large`, carimbo | 0,93 ms | 0,84 ms | −10% |
| `small`, carimbo | 0,24 ms | 0,21 ms | −12% |

Mesma máquina e método da linha de base acima (carga média 6,3 na rodada de depois). Os demais
cenários ficaram dentro de ±5%, que é o ruído desta máquina. **Pixels iguais:** `LargeDabGolden`
(seis casos de carimbo grande fixados por hash, gravados com o motor de antes), `GoldenReplay` e
os hashes de `Bristles`/`BrushEditorEngine` sem regenerar; CTest 109/109.

### Pincel gigante: segunda rodada, a borda esfumada (2026-12-13)

Feito, de novo sem mudar nenhum byte:
- **Mistura por pixel em SSE2** (`brush/brush_tile_stamper_color_blend.hpp`): `BlendColorPixel`
  calcula e quantiza os quatro canais de uma vez (dois `double` por registrador), sem o desvio por
  canal do "valor já é inteiro". A conta antiga ficou como `BlendColorPixelReference`; o teste
  `ColorBlendPixel` (conjunto `BrushEditorEngine`) compara as duas em 3 milhões de casos sorteados
  mais uma varredura de alfas e tintas inteiras. Vale para todo o modo Cor (borda, ponta
  customizada, textura, seleção), em qualquer tamanho de pincel.
- **Cobertura total fora do miolo**: os pixels da borda que ainda têm o alfa cheio do carimbo usam a
  mesma tabela de cores do miolo (`ConstantAlphaBlender`, em `brush_tile_stamper_blend_cache.hpp`).
  Só a partir de 16384 pixels no trecho do ladrilho (`kConstantAlphaMinPixels`): montar a tabela
  custa 255 divisões e, sem esse limite, cerdas a 64 px ficaram **31% mais lentas** (medido e
  corrigido antes de fechar).

Medição intercalada contra o commit anterior (as duas versões alternadas na mesma carga, total do
carimbo em ms por cenário, mediana de 5 a 7 rodadas; carga média da máquina entre 6 e 17):

| Cenário | Antes | Depois | Variação |
|---|---|---|---|
| `huge`, carimbo (p50 por evento) | 30,8 ms | 24,5 ms | −20% |
| `large`, carimbo | 85,9 | 67,7 | −21% |
| `small`, carimbo | 13,8 | 11,5 | −16% |
| `bristles` 600 px, sem / com cerdas | 109,7 / 100,0 | 79,8 / 65,8 | −27% / −34% |
| `bristles` 200 px, sem / com cerdas | 30,5 / 21,7 | 22,2 / 19,1 | −27% / −12% |
| `bristles` 64 px, sem / com cerdas | 4,0 / 3,8 | 3,4 / 3,3 | −16% / −12% |
| `carry_ink` 600 / 200 / 64 px, desligado | 104,4 / 30,8 / 4,2 | 80,7 / 21,1 / 3,3 | −23% / −32% / −21% |
| `carry_ink` ligado, `smudge`, `smudge_pigment`, `oil_real` | | | dentro do ruído (outros modos de carimbo) |

Composição não mudou (não foi tocada). **Pixels iguais:** `LargeDabGolden`, `GoldenReplay` e os
hashes de cerdas sem regenerar; CTest 109/109 duas vezes.

**O que sobrou** (o `huge` ficou em ~24 ms de carimbo + 12 ms de composição por evento, ainda longe
dos 5 a 8 ms): a composição foi para a terceira rodada, abaixo; o resto da borda esfumada e a
alocação de ladrilho estão nas pendências do roadmap.

### Pincel gigante: terceira rodada, a composição (2026-12-13)

Medido antes de mexer (cronômetros temporários, já retirados; `huge`, 10 eventos, 2193 ladrilhos):
o tempo de CPU se dividia em três partes parecidas, **converter para a tela** (~230 ms), **misturar
a camada ativa** (~230 ms) e **montar a base** das camadas de baixo (~290 ms, quase tudo nos 170
ladrilhos montados pela primeira vez). A cópia da projeção em cache, candidata da rodada anterior,
custava 8 ms: descartada. O achado maior foi outro: com a partição fixa por dono, **o trabalhador
mais carregado levava quase o dobro da média** (soma 124 ms de CPU, ideal 10 ms por trabalhador,
real 17 a 20 ms), e é ele que define o tempo da chamada.

Feito, sem mudar nenhum byte:
- **Cache de projeção do ladrilho, não do trabalhador** (`LockedProjectionCache`,
  `Renderer::CacheOf`): o ladrilho escolhe o cache pela posição e o acessa com trava; a base é
  composta fora dela. Antes o cache era de quem compunha, o que obrigava a partição fixa e fazia o
  `CompositeRect` (distribuição dinâmica) gravar a projeção num cache onde o traço seguinte não a
  procurava.
- **Roubo de trabalho no pool** (`TileCompositorPool::RunAffine`): o dono começa pelos próprios
  ladrilhos e quem termina ajuda nos dos outros. O `worker_index` da tarefa passou a ser o de quem
  executa (escolhe buffers), não o do dono.
- **Conversão para ARGB32 pré-multiplicado em SSE2** (`render/tile_pixel_convert.cpp`), 4 pixels
  por vez; a conta é inteira e a referência ficou ao lado.

Medição intercalada contra a versão anterior (total da composição em ms por cenário, mediana de 3
a 7 rodadas, carga média da máquina entre 10 e 17):

| Cenário | Antes | Depois | Variação |
|---|---|---|---|
| `huge` (p50 por evento) | 12,8 ms | 9,8 ms | −27% no total |
| `opacity` (mudar a opacidade de 1 camada em 12) | 44,8 | 14,2 | −68% |
| `bristles` 600 px, sem / com cerdas | 11,9 / 13,9 | 7,9 / 8,6 | −33% / −38% |
| `bristles` 64 px, sem / com cerdas | 4,8 / 5,1 | 4,1 / 4,0 | −15% / −21% |
| `small` | 7,6 | 6,3 | −17% |
| `large` | 36,0 | 32,3 | −10% |

O `opacity` ganhou mais porque era o caso do `CompositeRect` errando o cache. No `huge`, só o
balanceamento deu −24%; a conversão SSE2 somou pouco ali (o cenário passa ~1 MB de memória por
ladrilho e parece limitado pela banda de memória, não pela conta) e mais nos cenários de poucos
ladrilhos. O carimbo não foi tocado.

**Conferido:** `CompositorLayers` ganhou a comparação da conversão SSE2 com a referência (todo par
canal × alfa, vários comprimentos de linha); `TileComposite` ganhou o teste de roubo de trabalho
(partição de um dono só dividida por mais de um trabalhador) e continua conferindo a saída
bit-exata entre 1 e N trabalhadores; um arnês temporário com ThreadSanitizer compôs pelos três
caminhos (`CompositeRect`, `CompositeTiles`, 8 trabalhadores) com zero avisos e saída igual à de 1
trabalhador; CTest 109/109 duas vezes.

**Windows/Wine** (`build_windows_cross.sh --tests`, 2026-12-13): compila em Release e Debug, o
`--bench small` roda e a suíte dá **108/109**. Passam todos os testes das três rodadas
(`TileComposite`, `CompositorLayers`, `BrushEditorEngine`, `LargeDabGolden`, `GoldenReplay`,
`Bristles`). A única falha era o `CoopResume`, e **já existia**: o mesmo teste compilado do commit
`4f059a3` (anterior às três rodadas; `src/net` e o teste eram idênticos) falhava igual no Wine,
4 de 4.
- [x] **`CoopResume` no Wine** (teste 3, `test_coop_resume.cpp`): esperava que a Bia visse "Ana
  caiu" e depois "Ana voltou"; no Wine chegava só "Ana voltou". O teste cortava só o lado da
  Ana, e no Windows/Wine a reconexão dela (30 ms) chega ao Host antes do aviso de queda do socket
  antigo; o Host então retoma pelo ramo `!from_suspended` de `coop_host_resume.cpp`, que só
  anuncia a volta. O produto se comporta bem nos dois casos; o teste é que dependia da ordem do
  Linux. Agora ele corta as duas pontas (`DebugDropPeer` + `DebugDropConnection`), como o teste 2
  já fazia: a queda do Host entra na fila de eventos antes de a reconexão começar. Linux 8 de 8,
  Wine 6 de 6; os 18 testes de coop passam no Wine.

**O que sobrou na composição** (`huge` em ~10 ms por evento): banda de memória e primeira montagem
da base, nas pendências do roadmap.

### Óleo gigante: a leitura fora da folha (2026-12-18)

Queixa: riscar a folha de ponta a ponta, bem rápido, com um pincel de óleo no tamanho máximo travava.
Cenário novo para medir isso: `--bench sweep_oil` e `sweep_oil_real` (folha 3840×2160 pintada por
inteiro, pincel de fábrica em 5000 px, 8 eventos da caneta de um canto ao outro), e as versões
`_big` em 8000×8000 (`render/bench_sweep.cpp`; `bench_runner.cpp` ficou só com os cenários antigos
e as peças comuns foram para `bench_parts.hpp`).

Medido antes (Debug `-O3`, Ryzen 9 7900): o Pincel Óleo fazia o traço em 88 ms (11 carimbos); o
**Óleo Real levava 3225 ms** (41 carimbos, p50 de 466 ms por evento da caneta). Cronômetros
temporários, já retirados: 2162 ms na absorção do patch de tinta e 1467 ms no carimbo. A causa da
primeira parte: com a ponta de cerdas o patch tem 7073 px de lado, e a cada carimbo o motor relia
os 50 milhões de pixels dessa área, quando a folha tem 8,3 milhões. O que sobra é a borda repetida.

Feito, sem mudar nenhum byte (`SmudgeOutsideCells` em `brush/smudge_source.{hpp,cpp}`, usado por
`SmudgeAccumulator::UpdateCoarse` e `SmudgeMixPatch::UpdateCoarse`):
- **Colunas fora da folha**: as células inteiras à esquerda (ou à direita) da folha leem todas o
  mesmo pixel da borda. Calcula-se uma de cada lado e copia-se para as outras. A cópia faria as
  mesmas somas, na mesma ordem, com os mesmos valores.
- **Linhas fora da folha**: uma linha de células inteira acima (ou abaixo) da folha lê os mesmos
  pixels que a vizinha; a soma da anterior é reaproveitada.
- **Divisão dinâmica entre as threads** (`kSmudgeCoarseRowChunk`): as linhas de dentro da folha,
  que são as caras, ficam juntas no meio do patch; em fatias fixas caíam nas mesmas poucas threads.

Depois: `sweep_oil_real` **3225 → 1751 ms** (mediana de 3; absorção 2162 → 584 ms), p50 por evento
466 → 224 ms. `sweep_oil_real_big` (8000×8000, 104 carimbos) 12750 → 10095 ms: lá quase todo o
patch cai dentro da folha. `sweep_oil` 88 → 69 ms. Bytes iguais: `GiantSmudgeGolden` (6 casos de
dedo, óleo e pincel de tinta gigantes sobre folha menor que o patch, hashes gravados com o motor de
antes) e os goldens que já existiam. O que ficou por fazer está no ROADMAP, "Dedo gigante lento".

### Traço pesado: a tela acompanha (2026-12-18)

Queixa: com o Óleo Real no tamanho máximo, riscar a folha rápido deixava a janela parada até o
traço acabar. Com um pincel de 600–743 px em 3840×2160 (registro de uso do dia) acontecia o mesmo
em escala menor: centenas de carimbos por traço e a tela só mostrava o resultado no fim.

Causa: cada evento da caneta só volta quando todos os carimbos dele terminam, e a repintura é um
pedido atendido pelo laço de eventos. Com o motor mais lento que a caneta, os eventos se acumulam
e o laço atende a fila inteira antes de repintar. Medido (`HeavyStrokePresent`, janela 1280×720,
eventos entregues em fila, Debug `-O3`, Ryzen 9 7900): zero repinturas durante o traço.

Feito, sem mudar a ordem de nada:
- **Motor** (`BrushEngine::SetStampObserver`, `brush/brush_engine_progress.cpp`): depois de cada
  carimbo pintado, com os ladrilhos dele já em `LastDirtyTiles()`, o motor avisa quem observa. Todo
  carimbo passa por `NoteDirty` (comum, cerdas, fita). Sem observador nada muda; o motor segue sem Qt.
- **Canvas** (`ui/canvas/canvas_stroke_present.{hpp,cpp}`, `StrokePresentScope`): cada chamada do
  canvas ao motor (ponto da caneta, alcance do estabilizador, fim do traço, reta do Shift, cópias
  da simetria) fica envolvida. A cada carimbo confere-se há quanto tempo a tela não mostra o que o
  traço já pintou (`CanvasPerfMonitor::UnshownWorkMs`, zerado a cada quadro); passou de 33 ms
  (`kStrokePresentIntervalMs`), a área pintada e o anel do cursor são repintados ali mesmo com
  `QWidget::repaint`. A contagem atravessa eventos, então vale para um carimbo demorado e para
  muitos eventos acumulados. Nenhum evento é atendido no meio: os pontos chegam ao motor na ordem
  de sempre e o fim do traço, o desfazer e a sala não sabem da diferença.
- **Wayland** (`ui/common/window_system_flush.{hpp,cpp}`): lá o Qt só envia os quadros ao voltar
  para o laço de eventos ou quando faltam buffers. Sonda num KWin 6.8 sem tela, Qt 6.12: de 10
  repinturas seguidas a cada 100 ms, o compositor recebeu as 4 primeiras juntas, 400 ms depois da
  primeira. Com `wl_display_flush` depois de cada repintura, recebeu cada uma em menos de 0,1 ms.
  A função é achada pelo nome na biblioteca que o plugin do Qt já carregou (nada novo para
  compilar); em X11, Windows e offscreen não faz nada.

Antes → depois (3 rodadas de cada, a mudança desligada e religada no mesmo binário de teste):

| Cenário | Maior intervalo sem repintura | Repinturas no traço | Traço inteiro |
|---|---|---|---|
| Óleo Real 5000 px, 3840×2160, 8 eventos | 1814–1917 ms → 74–87 ms | 0 → 38 | 1814–1917 → 2160–2254 ms |
| Óleo Real 600 px, 80 eventos acumulados | 1512–1663 ms → 37–39 ms | 0 → 43–45 | 1512–1663 → 1569–1624 ms |

O traço gigante ficou ~18% mais demorado no total: são 38 repinturas de janela inteira (~10 ms
cada) que antes não existiam. No pincel médio a diferença some no ruído. O motor sozinho não
piorou (`--bench sweep_oil_real`: 1843–1853 ms antes, com a máquina mais ocupada, 1683–1738 ms
depois). O tempo de carimbo do HUD desconta a repintura feita no meio do passo
(`CanvasPerfMonitor::TakeStrokePresentMs`), então continua medindo só o motor. No KWin sem tela,
com a plataforma Wayland de verdade, o mesmo teste passou e o compositor recebeu os quadros
espaçados em 42 ms na média (maior 87 ms; medido com o cenário médio ainda em 240 eventos).

Bytes iguais: o teste compara o documento com o mesmo traço feito direto no motor, sem janela
(`tests/canvas_pixel_hash.hpp`), confere desfazer e refazer, um passo só no histórico e a ordem dos
ganchos da sala (começo, 8 pontos, fim com os retratos). Um traço leve continua repintando só
pelo laço de eventos (teste 3). Sem a mudança o teste falha em "0 repinturas no meio".

O alvo de 50 ms não foi atingido no pincel de 5000 px (74–87 ms: um carimbo de folha inteira mais
a repintura). O que falta está no ROADMAP, "Dedo gigante lento".

### Traço pesado: a fila (2026-12-18)

Com a tela acompanhando, a janela ainda não atendia nada enquanto os eventos acumulados da caneta
não acabavam. Pedido do usuário: fila de pontos com orçamento por quadro. Muda QUANDO cada evento
é pintado; a ordem do que acontece no documento é a mesma.

`ui/canvas/canvas_stroke_queue.{hpp,cpp}` (`CanvasStrokeQueue`, um objeto filho do canvas):
- **Quando guarda**: movimento ou soltar (caneta ou mouse) vindo do sistema, com um traço em
  andamento que já deixou pintura esperando por mais de 12 ms (`kStrokeQueueBudgetMs`) ou cujo
  último passo custou mais que isso; e todo movimento seguinte enquanto houver fila. O evento é
  copiado (`QEvent::clone`) e, na vez dele, reentregue por `CanvasWidget::event`: passa pelo mesmo
  código de sempre. O aperto nunca entra na fila.
- **Consumidor**: um temporizador de 0 ms pinta itens por 12 ms e devolve a vez; a repintura
  normal acontece entre as fatias (a da parte anterior segue valendo dentro de um item demorado).
- **Estabilizador**: com movimentos guardados, o tique do temporizador não roda (ver "O tique do
  estabilizador marcava o traço", logo abaixo).
- **Ninguém age sobre um traço pela metade**: enquanto há fila, um filtro na aplicação esvazia a
  fila antes de entregar tecla, atalho, aperto, roda, gesto, menu de contexto, arrastar e soltar,
  fechar, soltar ou arrastar com botão em outro widget, e foco, tamanho ou ocultação do próprio
  canvas. `SetCanvas`, `SetActiveTool`, `Undo`, `Redo` e `GoToHistoryStep` também esvaziam.
  Repintura, temporizadores e arrumação da interface passam sem esvaziar. Medido com a janela
  principal inteira: a primeira versão esvaziava no `Resize` de um rótulo do rodapé (as
  coordenadas do cursor), 42 itens de uma vez; por isso foco, tamanho e ocultação só contam no
  canvas. Depois disso, nenhum esvaziamento fora do previsto, em offscreen e no Wayland.
- **Só eventos do sistema** (`QEvent::spontaneous`): quem chama `sendEvent` (testes, código da
  casa) continua vendo o efeito na volta da chamada. Em sala do Draw Coop a fila não se forma.
  Liga e desliga em Preferências → Teclas e caneta; `DRAW_STROKE_QUEUE=0` desliga por cima (diagnóstico).

Antes → depois (3 rodadas na mesma carga; "antes" é a parte anterior, sem fila):

| Cenário | Janela presa pelos eventos | Traço pronto em | Repinturas | Maior intervalo sem repintura |
|---|---|---|---|---|
| Óleo Real 5000 px, 8 eventos | 2370–2425 ms → 43–48 ms | 2370–2425 → 2338–2551 ms | 38 → 47 | 77–84 → 75–83 ms |
| Óleo Real 600 px, 80 eventos | 1649–1880 ms → 14–31 ms | 1649–1880 → 1736–1795 ms | 45–51 → 76–80 | 38–41 → 37–38 ms |

No traço gigante de 8 eventos o laço de eventos foi atendido 9 vezes no meio (antes, nenhuma): a
menor fatia é um evento da caneta, e cada um ali solta ~5 carimbos de folha inteira. Com a caneta
de verdade os eventos são muitos e pequenos.

`StrokeQueueUi` (eventos de mouse entregues como os do sistema, por `qt_handleMouseEvent`):
documento igual ao do motor sozinho, um passo de desfazer, ordem dos ganchos da sala; tecla no
meio da fila só é atendida depois de todos os pontos; desfazer com fila pendente espera o traço
terminar; segundo traço começa depois do primeiro; traço leve não forma fila; com estabilizador o
traço guardado sai igual ao do motor sozinho. Com `DRAW_STROKE_QUEUE=0` o teste falha em
"queued > 0". No KWin sem tela
(Wayland de verdade) o teste passou e o compositor recebeu 285 quadros.

Não coberto por teste: `QTabletEvent` (o teste injeta mouse), sala, e o relógio do airbrush
parado com fila. Auditados e deixados como estavam: o autosave (grava o traço no ponto em que
estiver, como já fazia entre dois eventos) e o aviso da forma automática (pode atrasar).

**Forma automática e reta do Shift (mesmo dia, depois de um registro de uso).** Numa folha
9999×9999 com pincel de 5000 px o usuário ainda viu a janela parar: o registro mostrava um segundo
traço começando no mesmo ponto do primeiro, 124 ms depois dele, com 153 carimbos em 8,5 s. É a
forma automática: ao segurar a caneta no fim, `DrawShapeStroke` desfaz o traço à mão e pinta a
forma inteira chamando o motor direto, fora da repintura e da fila. Reproduzido (janela 1280×720,
Óleo Real de 5000 px, 40 eventos e a caneta segurada): o redesenho levava 10,8 s **sem nenhuma
repintura**. Agora ele roda dentro de um `StrokePresentScope`, cada passo marca o que pintou e os
ladrilhos do traço à mão desfeito são marcados antes: **71 repinturas em 11,7 s, maior intervalo
296 ms**. A reta do Shift (`DrawStraightLine`) já repintava no meio, mas só o último carimbo;
passou a marcar cada passo. Testes 4 e 5 do `HeavyStrokePresent`: a forma automática ia de 1 para
13 repinturas durante o soltar (o teste falha sem a correção) e a reta tem 36; nos dois o
documento é igual ao de uma janela que nunca repinta.
**O anel do cursor fica na caneta (mesmo dia, depois da queixa "o cursor ficou mais lento e
trava no meio").** Com a fila, o anel só andava quando o movimento guardado era pintado: ficava
para trás da caneta e avançava aos trancos (pincel de 600 px em 3840×2160, o registro de uso). O
cursor do sistema é invisível nas ferramentas de pincel, então o anel é o único cursor. Agora cada
movimento guardado leva o anel na hora para a posição dele (`CanvasStrokeQueue::LiveCursor`, lido
por `CanvasBrushDragHandler::RingCenter`); o traço atrasa, o cursor não. Quando a fila esvazia o
anel volta a ser o do último ponto pintado, que é o mesmo lugar. Teste 4 do `StrokeQueueUi`: com
79 movimentos ainda na fila o anel já está onde a caneta parou (antes estava no primeiro ponto, e o
teste falha sem a correção), e no fim a tela das repinturas parciais é igual à de uma repintura
inteira (nenhum resto de anel). Limite que sobra: o anel só é repintado entre dois itens da fila,
então com carimbos de 100 ms ou mais ele anda no ritmo dos carimbos.

**O tique do estabilizador marcava o traço (mesmo dia; o usuário mostrou a pintura com as
marcas).** Regressão da primeira versão da fila: ela punha o tique do temporizador do estabilizador
na fila, entre os movimentos guardados. Cada tique é um passo a mais do estabilizador, com 8,33 ms
fixos em vez do relógio dos eventos, e ainda adianta o relógio interno dele (os eventos seguintes
caem no mesmo passo fixo). Com a janela ocupada o temporizador quase não rodava; com a fila a
janela fica livre e ele roda a cada volta do laço. Sonda em tempo real (Óleo Real de 600 px,
estabilizador 3, risco de 450 ms, 125 e 1000 eventos por segundo): **19 e 17 tiques no meio do
traço com a fila, contra 3 e 0 sem ela.** O teste da primeira versão não pegava: entregava todos os
eventos de uma vez (os tiques caíam depois do soltar) e, com estabilizador, só conferia que o traço
terminava. Corrigido: com movimento guardado o tique é descartado (`CanvasStrokeQueue::SwallowTick`),
porque a caneta já andou depois dele e é o movimento guardado que leva o estabilizador; sem fila
o tique roda como sempre. A sonda passou a dar 2 e 0 tiques com a fila (6 e 0 sem ela). Teste 6 do
`StrokeQueueUi`, refeito: estabilizador ligado, a caneta chega em duas levas com o laço rodando
entre elas (o temporizador dispara com fila pendente) e o documento é igual, byte a byte, ao do
motor sozinho sem nenhum tique; com os tiques rodando no meio, a suíte falha já no teste 1.
Lição: "os mesmos pontos na mesma ordem" inclui os tiques; todo teste de equivalência do traço
precisa de um caso com estabilizador e com o laço de eventos rodando no meio.

**Opção nas Preferências (mesmo dia, a pedido do usuário).** A fila liga e desliga em
Preferências → Teclas e caneta: "Em traço pesado, não prender o cursor nem a
janela" (`InputSettings::stroke_queue`, de fábrica ligada). Vai no mesmo trecho do `settings.bin`
que a opção de WinTab, num bit que significa "desligada": arquivo antigo, sem o bit, fica com o
padrão. O canvas a recebe por `SetInputSettings`, como o resto da entrada; uma fila já formada é
pintada até o fim, só não começa outra. `DRAW_STROKE_QUEUE=0` continua desligando por cima da
opção. Testes: ida e volta no arquivo (`UserSettings`, `PenButtonsUi`), a caixa da página
(`PenButtonsUi`) e o comportamento (teste 7 do `StrokeQueueUi`: desligada, o traço gigante é
pintado dentro dos eventos e termina no soltar, com o mesmo documento; religada, a fila volta).
As peças do teste da fila foram para `tests/stroke_queue_fixture.hpp`.

O que esse cenário tem de lento e não mudou: cada carimbo de 5000 px nessa folha custa 100–150 ms,
então a tela anda a 6–8 quadros por segundo durante o traço, e a forma automática pinta o traço
uma segunda vez (os 11 s do traço viram 22 s). Durante o redesenho a janela mostra o progresso,
mas não atende entrada: ele é um item só.

### Pincelada em segundo plano: prova de conceito (2026-12-18)

A variante "publicar o gesto primeiro e finalizar a pigmentação em segundo plano" do
`brainstorm_otimization.md` (ideia 5). **Desligada de fábrica**; liga em Preferências → Teclas e
caneta ("Experimental: pincel de pigmento em segundo plano", `InputSettings::stroke_worker`, um bit
a mais no trecho de entrada do `settings.bin`) ou com `DRAW_STROKE_WORKER=1` no ambiente.

O desenho final saiu de quatro voltas com o usuário no mesmo dia: (1) silhueta e troca no fim —
travava no traço seguinte, que esperava o cálculo do anterior (2492 ms no pincel de 5000 px, 686 ms
no de 600 px); (2) tinta em lotes sem silhueta — o usuário pediu a silhueta de volta e que clique e
zoom não travassem; (3) o que ficou — com uma quarta volta, a silhueta deixou de piscar em traço
curto: agora só entra depois de o motor gastar 120 ms no traço em curso (o que entra atrás de outro
já nasce com ela):

- **Motor** (`brush/stroke_worker.{hpp,cpp}`, sem Qt): uma thread própria recebe, de cada traço,
  começo, pontos, tiques do estabilizador e fim, e os aplica na mesma ordem a um `BrushEngine` só
  dela, sobre uma cópia do documento que divide os ladrilhos com o original
  (`ShareCanvasSnapshot`, a do autosave). **Traços encadeados**: um traço novo entra na mesma fila
  e é pintado em cima do anterior. Volta para a janela: o progresso (a cada 50 ms e quando
  alcança a caneta) em cópias de ladrilhos; no fim de cada traço, o antes em retratos privados do
  motor e o depois como os próprios ladrilhos da geração privada. O documento e o histórico
  passam a dividi-los; a primeira escrita em qualquer um copia antes (cópia na escrita), como
  manda o `ShareTiles`.
- **Canvas** (`ui/canvas/canvas_stroke_worker.{hpp,cpp}`): o evento da caneta só entrega o ponto.
  A **silhueta** do gesto só entra quando o motor já gastou 120 ms no traço em curso (o overlay de
  traços remotos da sala, em cinza translúcido; um ponto a cada 10% do tamanho do pincel,
  guardados até a hora de desenhar o gesto inteiro): um traço curto não a pisca, e um traço que
  entra atrás de outro já nasce com ela. A **tinta exata entra aos poucos**: os
  ladrilhos do progresso vão para o documento e são recompostos na tela 24 por vez a cada 33 ms.
  No fim de cada traço os ladrilhos finais entram, UM passo de desfazer é registrado e a silhueta
  dele some; se a espera passa de 150 ms depois de soltar, aparece "Aplicando pincelada…".
- **A pincelada pertence ao documento em que começou** (quarta volta: o usuário trocou de aba e
  apertou Espaço e a janela esperou). Trocar de aba não a interrompe; o resultado entra nesse
  documento e no histórico dele mesmo fora da tela.
- **O que espera a pincelada** (ela é encerrada, calculada e publicada antes): tudo o que vai
  alterar o documento dela — toda `DocumentTransaction` avisa antes de mexer
  (`SetBeforeMutationHook`, `core/history/document_transaction_hook.cpp`), mais desfazer e
  refazer, clique na folha que vá para outra ferramenta e a reta do Shift —; salvar, exportar e
  fechar; clique em menu ou no painel de camadas; tecla que não seja só de segurar (Shift, Ctrl,
  Alt, Espaço); botão lateral da caneta. **O que não espera**: roda e zoom, mover a vista, trocar
  de aba, clicar nos outros painéis, outro traço de pigmento na mesma camada. A versão anterior
  decidia pelo widget sob o cursor em coordenadas globais, que no Wayland não são confiáveis:
  todo clique na folha acabava esperando.
- **Salvamento automático**: só roda com o canvas parado (`CanvasStrokeHandler::StrokeBusy`: sem
  traço aberto, pincelada pendente nem fila); senão tenta de novo em 2 s. Vale também para o traço
  pintado na hora.
- **Só o que a prova cobre**: pincel de pigmento (modo dedo com mistura de pigmento, sem airbrush),
  camada raster, fora de sala, sem simetria, máscara, régua, perspectiva nem gravação de sessão.

Medido na janela principal inteira (documento 3840×2160 pintado, três traços seguidos em tempo
real, 250 pontos a cada 2 ms, sem esperar entre eles; a mão leva 1500 ms):

| Pincel | Riscar os três levou | Pior aperto de traço | Tudo pronto em | Maior pausa da janela |
|---|---|---|---|---|
| Óleo Real 600 px | 1553–1583 ms | 0,17–0,19 ms | 1856–1857 ms | 50–74 ms |
| Óleo Real 5000 px | 1630 ms | 0,17–0,22 ms | 4625 ms | 111 ms |

Antes de rarear os pontos da silhueta, o pincel de 5000 px tinha pausas de 270–357 ms: cada
repintura redesenhava um caminho de 1250 px de largura com centenas de pontos (30–105 ms).

`StrokeWorkerUi` (9 casos): a silhueta só entra depois de o cálculo passar de 120 ms de motor (o
traço curto começa sem ela, e o que entra atrás de outro já nasce com ela); tinta chegando antes de
o traço acabar, sem passo de desfazer ainda; resultado byte a byte igual ao do motor sozinho; a roda
dá zoom sem esperar;
tecla espera e, com a caneta na mesa, encerra o traço; Shift não encerra; segundo traço riscado
com o primeiro pendente, publicados na ordem com um desfazer por traço (o retrato do segundo é o
fim do primeiro); desfazer, reta do Shift e troca de documento esperam; com estabilizador o
resultado é o mesmo; pincel comum, ganchos da sala e chave desligada seguem o caminho de sempre.
Os três seguintes, da revisão de segurança e memória: depois de um encerramento à força o traço
seguinte volta a mostrar a tinta (o lote de progresso não deixa o aviso preso); publicar nunca
recua o relógio de secagem; o retrato do histórico dividido com a grade viva sobrevive a um traço
posterior (cada lado copia antes de escrever). O nono fecha o caso do aviso: um traço curto depois
de um pesado não pisca a silhueta (o tempo que conta é o do traço em curso).

Na revisão de 2026-12-18, sem mexer nos pixels nem no desfazer por traço: o resultado e o
histórico deixaram de copiar ladrilhos (`ShareTilesOf` + `AdoptNewTiles`/`AdoptNewWetTiles`; a
cópia na escrita protege os dois lados), o que tira ~512 KB por ladrilho tocado (a cópia do
resultado mais a do retrato do histórico; ~69 MB num traço de 5000 px que toca 135) e a cópia de
~2–3 ms por resultado mais ~2–10 ms por
commit do histórico; a entrega do progresso se cala enquanto a janela não recolheu o lote
anterior (`progress_announced_`); um encerramento à força descarta o lote pendente
(`DiscardProgress`) em vez de prender o aviso; o relógio de secagem publicado é o maior entre o
documento e o resultado; e `StrokeWorker::Stop()` (no destrutor do job) para e junta a thread
antes de os membros sumirem. O tempo de ponta a ponta continua mandado pelo motor (~1720–1794 ms
no traço de 5000 px, dentro do ruído de 1731–1748 ms de antes).

Não feito nesta prova (está no ROADMAP): operações de camada que não passem por uma transação
não esperam a pincelada; teto de memória com volta para o caminho de sempre; cancelar a pincelada; forma automática; a silhueta não é recortada na folha; sem
verificador de corrida de threads (só os testes repetidos).

### Óleo Real médio: divisão dinâmica das linhas na absorção (2026-12-18)

Onde vai o tempo no caso de uso real (Óleo Real de 600 px em 3840×2160, 329 carimbos de 2,4 ms,
cronômetros temporários já retirados): 60% é `SmudgeMixPatch::Update`, que absorve a tinta sob a
ponta antes de cada carimbo, e 39% é pintar. Cenário novo para repetir a medida:
`--bench sweep_oil_real_mid` (`RunSweepBench` ganhou tamanho e número de eventos).

No patch de passo 1 as linhas eram divididas em fatias fixas (`schedule(static)`). As linhas do
meio, onde a tinta acabou de mudar, pedem recodificação para pigmento; as das pontas saem do
cache. Com fatias fixas, a thread mais lenta levava 1,43 ms por carimbo e a média 0,83: umas
esperavam as outras. Trocado por `schedule(dynamic, kSmudgeFineRowChunk)` (2 linhas por fatia), o
mesmo que o caminho em blocos do pincel gigante já usava. Cada linha é independente: mesmos bytes
(goldens `BrushStrokeEngine`, `BrushEditorEngine` e `GoldenReplay` passam).

Antes → depois, motor total do traço, 3 rodadas de cada (`taskset -c` para limitar os núcleos):

| Cenário | 12 núcleos | 4 núcleos | 2 núcleos |
|---|---|---|---|
| Óleo Real 600 px, 60 eventos (`sweep_oil_real_mid`) | 787–821 → 717–800 ms | 1741–1819 → 1565–1708 ms | 3128–3254 → 2713–2815 ms |
| Óleo Real 400 px (`oil_real_large`) | 86–124 → 75–81 ms | | 317–350 → 283–353 ms |
| Óleo Real 48 px (`oil_real`) | 35–45 → 33–40 ms | | 89–102 → 78–92 ms |

Pela mediana: −9% com 12 núcleos, −10% com 4 e −12% com 2 no pincel de 600 px; nenhum caso piorou.
Rendimento do traço inteiro por núcleos, medido no mesmo dia (antes da troca): pincel comum de
5000 px 364 → 207 → 125 → 76 → 80 ms com 1, 2, 4, 8 e 12 núcleos (para de ganhar em 8); Óleo
Real de 5000 px 15 500 → 8 077 → 4 335 → 2 364 → 1 818 ms. Com 24 threads nenhum dos dois melhora.
Tentado e sem ganho: não atualizar os cantos do patch que a ponta nunca amostra (−4% com 12
núcleos; os cantos já são baratos) e manter as threads em espera ativa entre carimbos.

### Revisão de otimização (2026-12-12, medida)

Três ganhos fora das frentes, todos com antes/depois na mesma máquina e saída conferida. A suíte
ficou verde em cada passo.

- [x] **Expandir/encolher seleção com canto redondo** (`core/selection_morph.cpp`). O disco
  procurava fonte nas 2r+1 linhas vizinhas para todo pixel. Agora o resultado do quadrado de mesmo
  raio (O(área)) decide os pixels longe da borda (o disco cabe no quadrado), e só a faixa da borda
  faz a busca. Seleção irregular 2000×2000, `-O2`: +64 px 331 → 71 ms; −64 px 352 → 65 ms;
  +16 px 86 → 18 ms; sem arredondar, igual. Saída bit a bit idêntica (hash da máscara), também com
  a seleção encostada na borda do canvas.
- [x] **Redimensionar e recortar canvas sem copiar as camadas** (`core/history_operations.cpp`,
  `ui/canvas/canvas_resize_handler.cpp`). O snapshot do histórico e o desfazer/refazer usam
  `SparseGrid::ShareTiles` (cópia na escrita) em vez de cópia profunda. 6 camadas cheias de
  4000×4000: gravar 227 → 0,1 ms; desfazer 131 → 0,1 ms; refazer 28 → ~0 ms. Pintar depois do
  refazer não altera o estado guardado (conferido).
- [x] **Histórico conta ladrilho dividido uma vez** (`CropCanvasData::Bytes`, em
  `core/history_manager.cpp`). Os lados antes/depois que dividem o mesmo ladrilho contam uma vez
  por item; a divisão com a camada viva segue contada (conservador). Mesmo cenário acima, crescendo
  sem deslocar: 768 → 384 MB contados; antes o passo passava do teto de 512 MB e apagava o passo
  anterior, agora os dois ficam. Teste `TestSnapshotBytesCountsSharedTilesOnce` em
  `test_canvas_resize.cpp`.

---

### Suíte de testes: conjuntos por família (2026-12-14)

Pedido do usuário: juntar testes e diminuir a quantidade de entradas. Medido antes: 111 entradas
no CTest, 28,4 s em série no Linux (19 s com `-j2`) e **614,8 s no Wine**, onde abrir um processo
custa uns 5 s por teste, mais que quase todo teste.

Feito:
- **`draw_suite_member(<grupo> <Conjunto> <Nome> arquivo.cpp)`**: os testes pequenos da mesma
  família dividem uma entrada do CTest e um processo. 17 conjuntos nos três grupos (lista no
  `AGENTS.md`), mais o `BrushEditorEngine` que já existia. Cada teste continua rodando sozinho
  (`<grupo> <Nome>`), e o conjunto imprime o nome de cada um antes de rodá-lo.
- **Dois mini-grupos no lugar de quatro executáveis próprios**: `test_suite_tools` (mover e
  seleção, sem Qt) e `test_suite_brush_import` (importação de pincéis, só Qt Gui). As oito fontes
  de `src/ui/brush` compilavam duas vezes; agora uma.
- Ficaram com entrada e processo próprios os 26 testes que montam a janela inteira, medem tempo
  ou passam de meio segundo, e os três executáveis que precisam ser só seus.

| | Antes | Depois |
|---|---|---|
| Entradas no CTest | 111 | 48 (os mesmos 120 testes) |
| Executáveis de teste | 10 | 8 |
| Linux, em série | 28,4 s | 28,1 s |
| Linux, `ctest -j2` | ~19 s | ~19 s |
| Wine, suíte inteira | 614,8 s | 296 s |

No Linux o tempo não muda (abrir processo é barato; o teto é o `RESOURCE_LOCK` por executável,
que deixa o grupo de interface em série). O ganho é no Wine, pela metade.

**Achado no Wine, corrigido:** a primeira rodada agrupada falhou em `FloatingCanvas` e
`ImmersiveMode`, que nem foram agrupados. Causa antiga, que a ordem nova só expôs: no Linux cada
teste de interface aponta `HOME`/`XDG` para uma pasta temporária, mas no Windows o Qt acha a pasta
de dados pelo sistema, então todos os testes do executável dividiam `%APPDATA%\test_suite_ui`. O
layout salvo por um teste mudava o seguinte, e um diário de sessão deixado para trás travava o
próximo no diálogo de recuperação (teto de 300 s). O despachante (`suite_main.cpp.in`) agora apaga
as pastas de dados do executável de teste antes de cada teste, só no Windows. Conferido: suíte
inteira no Wine 48/48 duas vezes seguidas (296 s cada), a primeira partindo do estado que travava
e a segunda por cima do que a primeira deixou.

**Testes lentos, medidos e deixados como estão:** os que mais demoram no Linux ou esperam relógio
de propósito (`PerfMonitor` 1,4 s dormindo — resolvido, ver abaixo —, `AutoShapeUi` 0,8 s de pausa parada, os de coop com
prazos de reconexão) ou são de robustez por força bruta (`DrawIOBuffer`: 5047 truncagens e 400
corrupções em 1,1 s). Encurtar daria 1 a 2 s numa suíte de 19 s, com risco de teste instável.
- [x] `PerfMonitor` dormia 650 ms "para testar o decaimento" e não conferia nada depois.
  **Resolvido em 2026-12-14:** `CanvasPerfMonitor` ganhou relógio injetável (`SetClockForTest`) e
  `UpdateFps` ficou público; o teste anda o tempo num relógio falso e confere o decaimento (cai
  aos 300 ms de repouso, zera aos 650 ms). As outras esperas do teste (20×30 ms e 10×16 ms) também
  saíram. `PerfMonitor`: ~1,4 s → 0,06 s.
- [x] Os `WaitUntil` dos testes de coop giravam a 100% de CPU (`processEvents` não bloqueia).
  **Resolvido em 2026-12-14:** `tests/event_wait.hpp` (`DrawTest::PumpEventsFor`) dorme até o
  próximo evento (um timer limita a espera à fatia) e depois drena as rodadas seguintes como o
  `processEvents(flags, ms)` antigo. As 14 cópias de `WaitUntil` e os 3 `Pump` trocaram só a linha
  do `processEvents`. Testes de coop (`-R Coop -j1`): relógio igual (~9,5 s), CPU 10,3 → 4,5 s.
  **Achado no caminho:** vários testes esperavam só o `joined` do convidado, que vale antes de o
  Host processar o `Ready`; o giro antigo escondia a janela. `CoopBroadcast` e `CoopResume` agora
  esperam o RTT inicial (o Pong do Host só chega depois do `Ready`) e o `host.Peers()` do teste 8
  virou `WaitUntil`. Os outros arquivos com o mesmo padrão (`test_coop_session`,
  `test_coop_edit_session`, `test_coop_hardening`, `test_coop_layer_session`,
  `test_coop_linework_session`, `test_coop_p1_latency`, `test_coop_redo`, `test_coop_p2_gaps`)
  passam 5×5 com a drenagem, mas continuam dependendo dela.
