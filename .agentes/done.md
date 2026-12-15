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
