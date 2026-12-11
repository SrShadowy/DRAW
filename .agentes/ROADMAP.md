# ROADMAP — o que falta no DRAW

> Aqui fica o que está **por fazer**, cada frente com o seu **gate de saída** mensurável.
> O que já foi entregue (F0–F20, F23, F26, F28–F30, F35, F37 e outras) está em [`done.md`](done.md);
> referências a essas fases no código e em outros documentos apontam para lá.
>
> Regra de ouro: **uma frente por vez, com o código verde entre elas.** Refactor estrutural
> empilhado é a forma mais cara de perder uma semana.
>
> ⚠️ **Teto de memória da máquina (pedido do usuário, 2026-12-02)**: nenhuma frente pode
> estourar a RAM do usuário. Operações pesadas — snapshot de documento grande, canvas de
> estresse, `--profile large`/`--bench`, ASan/UBSan, build cruzado do Qt/MinGW, loops de
> repetição de testes, benchmark de 2000 rodadas — devem **medir a RAM livre antes** e
> **parar antes de consumir a folga**, deixando **no mínimo 1 GB livre** para o usuário
> conseguir salvar o projeto. Ao se aproximar do limite: interromper, reduzir o escopo
> (menos iterações / documento menor) e **avisar o usuário para salvar** antes de continuar.
> Vale também para o agente durante a execução, não só para o app. É uma **diretriz
> operacional anotada**, não um invariante de domínio nem código implementado; se virar
> guarda em runtime, o limite precisa de constante nomeada no cabeçalho do próprio domínio
> e de medição antes/depois (regra: sem número, não existe "mais rápido"/"seguro").

---

## F21 — Editor de Pincel completo [EM ANDAMENTO]

Pedido em 2026-12-09. Objetivo: um editor onde a pessoa **desenha o próprio pincel** (ponta e textura),
mexe em todas as opções do motor, cria efeitos e dinâmicas no nível dos pincéis do Krita e, no fim,
monta um pincel que se comporta como um real, misturando cores.

**Já entregue** (ver [`done.md`](done.md)): catálogo de parâmetros (F21a), editor completo (F21b–F21d:
prévia com pressão/inclinação simuladas, duplicar/comparar, controles visíveis por pincel,
`.drawbrush` básico, ponta/textura da seleção), sensores com curva (F21e), pincel que carrega tinta
(F21f, coop v4), cerdas (F21g, coop v5), um `.drawbrush` por pincel com migração do JSON
(F21i) e os blocos de ponta animada, textura e ponta procedurais,
variação de cor, miniatura e fita, e a tinta molhada entre traços (F21h, ADR 002, coop v6).

**Ponto de partida do que falta** (conferido em 2026-12-11): o motor já usa `azimuth` (cerdas),
recolhe tinta pela ponta inteira (patch da F21f) ou por cerda (F21g) e a tinta fica molhada entre
traços (F21h). Falta parar de gravar PNG no editor/importação.

### Sub-fases (nesta ordem)

- [x] **F21h — Tinta molhada entre traços.** Feita em 2026-12-11 ([ADR 002](adr/002-tinta-molhada.md),
  medições e limitações em `done.md`). Pendência declarada: no coop, desfazer não devolve a umidade.

- [ ] **F21i (resto).** Feito em 2026-12-11: pacote `.drawbrushes` no "Importar" e em "Exportar
  Pincéis Personalizados" (ver F21i em `done.md`). Falta: editor e importação deixarem de gravar PNG
  em `tips/`/`textures/` (o armazenamento por pincel já guarda as máscaras).

### Gate de saída (por sub-fase)

- Parâmetro novo no valor padrão = traço idêntico bit a bit (GoldenReplay sem regenerar).
- Pincel salvo antes da F21 abre igual; o que for novo faz round-trip no JSON e no coop (com versão
  de protocolo nova quando o formato mudar).
- Prévia e canvas geram os mesmos pixels para o mesmo traço (teste, a partir da F21b).
- G3 = 0, G4 vazio, G5 vazio, G7 sem crescimento.
- F21f–F21h: custo por carimbo medido antes e depois (pincéis de 64, 200 e 600 px).

### Decisões em aberto (responder antes da sub-fase indicada)

Nenhuma. (Respondidas: controles visíveis da F21c **por pincel**; F21h = **molhada entre traços,
sem escorrer**, e ADR 002 aprovado, em 2026-12-11.)

---

## F22 — Liquify suave em várias camadas [PLANEJADA]

Escopo novo pedido pelo usuário em 2026-12-09 ("Smooth multi-layer liquify"). Objetivo: deformar o
desenho com um pincel, sem serrilhar nem borrar a cada passada, movendo **várias camadas juntas** para
linha, cor e sombra continuarem alinhadas.

Independe da F21.

### Ponto de partida (conferido no código em 2026-12-09)

- Não há ferramenta de liquify nem de deformação livre em `tools/`.
- Pastas de camada existem (`LayerType::Folder`, `ParentFolderId`); o painel não tem seleção
  múltipla de camadas.
- `HistoryItem` de pixels guarda **uma** camada: falta o item que desfaz várias de uma vez.

### Contrato de qualidade ("suave")

- As pinceladas acumulam um **campo de deslocamento**; os pixels saem sempre do **original**, com uma
  única reamostragem. Passar dez vezes não pode borrar dez vezes.
- O mesmo campo vale para todas as camadas escolhidas.
- Interpolação com alfa pré-multiplicado (I9: armazenamento continua straight), sem halo nas bordas.

### Sub-fases (nesta ordem)

- [ ] **F22a — Motor** (puro C++, sem Qt): campo de deslocamento esparso por ladrilho e reamostragem.
  Modos: empurrar, girar (horário e anti-horário), encolher, inflar, restaurar e suavizar o campo.
  Controles: tamanho, força, dureza e pressão.
- [ ] **F22b — Ferramenta numa camada.** Prévia ao vivo, aplicar e cancelar, respeitando seleção,
  camada bloqueada e transparência bloqueada. Desfazer volta a sessão aplicada inteira.
- [ ] **F22c — Várias camadas.** Aplicar numa pasta ou nas camadas escolhidas no painel (seleção
  múltipla nova, por `Layer::Id()`), com **um** passo de desfazer para todas (I1, I2, I3).
- [ ] **F22d — Coop.** Mensagem própria com o gesto, para os dois lados chegarem aos mesmos pixels
  (I8). Até lá, a ferramenta fica desabilitada em sessão coop.

### Gate de saída

- Campo zero = camada idêntica bit a bit; restaurar tudo devolve o original.
- Mesmo gesto = mesmos pixels, no Linux e no Wine.
- Uma sessão em N camadas = um item de desfazer, contado em `Bytes()`.
- Medir o tempo por evento (pincéis de 100 e 500 px; 1, 4 e 12 camadas) e o pico de RAM, respeitando
  o teto de memória do topo deste arquivo. A meta de fluidez é fixada depois da primeira medição.
- G3 = 0, G4 vazio, G5 vazio, G7 sem crescimento.

### Decisões em aberto

1. Camadas Linework: ficam de fora da primeira versão (proposta) ou os nós também deformam?
2. As camadas são escolhidas por pasta, por seleção múltipla, ou as duas (proposta)?

---

## F24–F34 — Recursos de conforto e paridade [PLANEJADAS]

Escopo novo aceito pelo usuário em 2026-12-09. A numeração segue a ordem de prioridade sugerida; não
há dependência obrigatória entre elas. Detalhar sub-fases e gate de saída antes de começar cada uma.

Pesos medidos no código em 2026-12-09 (P < M < G). F33 é só uma ideia para o futuro; as demais têm a
mesma relevância para o usuário: F24 G, F25 M/G (o compositor, o `.draw` e o `.sai2` já tratam
máscara; falta criar, pintar nela, desfazer e coop), F27 M/G, F31 G, F32 G, F34 M.

| Fase | Recurso | O que entrega | Cuidado |
|---|---|---|---|
| [ ] F24 | **PSD** (abrir e salvar) | Camadas, pastas, modos de mesclagem, opacidade e clipping | Motor sem Qt; arquivo recebido é entrada não confiável; round-trip testado (I10); declarar o que se perde |
| [ ] F25 | **Máscara de camada** | Esconder e revelar sem apagar pixels | Um compositor só (I6); desfazer (I2), `.draw` versionado (I10), coop |
| [ ] F27 | **Simetria** | Espelho vertical, horizontal e radial ao desenhar | Um passo de desfazer por traço; mesmo resultado no replay e no coop (I8) |
| [ ] F31 | **Réguas de perspectiva** | Guias de 1, 2 e 3 pontos que prendem o traço | O ajuste acontece antes do motor de pincel (I8) |
| [ ] F32 | **Camadas de ajuste** | Matiz/saturação, brilho e curvas sem alterar os pixels | Mexe no compositor: medir antes e depois; `.draw` versionado (I10) |
| [ ] F34 | **Organizar pincéis e favoritos** | Arrastar pincel para outra sub-ferramenta; ícone de identificação; favorito na barra de ferramentas; nome inteiro na paleta | Só UI e preferências: não muda pixels (I8) nem o coop. Ver seção abaixo |
| [ ] F33 | **Timelapse** — *opcional, menor prioridade* | Gravar o processo do desenho | A pessoa já pode gravar a tela. Não descartado; só depois de todas as outras |

### F34 — Organizar pincéis e favoritos [PLANEJADA]

Pedido do usuário em 2026-12-09, com um print da paleta mostrando setas dos pincéis para os ícones
da barra de ferramentas da esquerda. Peso: M. Só interface e preferências: não muda pixels (I8),
não entra no undo (I2) nem no coop.

**Ponto de partida** (conferido no código em 2026-12-09):
- Os pincéis criados e importados aparecem só na sub-ferramenta **Pincel**
  (`BrushPaletteWidget`, `ToolCategory::Brush`).
- O `BrushPreset::category` é só um texto ("Pintura", "Custom"...) e não decide em qual
  sub-ferramenta o pincel aparece.
- O ícone da célula é a amostra do traço (`BrushIconFactory::GetPresetIcon`).
- A barra da esquerda (`ToolStripWidget`) só tem as ferramentas fixas.

**Sub-fases** (nesta ordem):
- [ ] **F34a — Mover para outra sub-ferramenta.**
  - Na paleta: arrastar a célula de um pincel e soltar sobre um ícone da barra da esquerda (Pincel,
    Borracha, Aquarela...). O pincel passa a aparecer naquela sub-ferramenta (ex.: "Borracha" e
    "Borrão" na Borracha, "Corrente" e "Renda" juntas).
  - Também arrastar para reordenar dentro da mesma sub-ferramenta.
  - No editor de pincel: campo "Sub-ferramenta" (lista) no cabeçalho, junto de Nome e Categoria.
  - Guardar no preset (campo novo, ex.: `tool_category`; sem o campo = Pincel, como hoje).
  - O modo de pintura não muda: um pincel de modo Cor colocado na Borracha continua pintando cor.
    É só organização.
- [ ] **F34b — Ícone de identificação.** Opcional por pincel; não é a ponta e não pinta.
  - Escolher entre ícones do tema (pincel, lápis, aerógrafo, corrente, renda, folha, estrela...),
    importar uma imagem pequena, ou desenhar num mini-canvas (o `BrushMaskEditor` serve).
  - Aparece na célula da paleta, ao lado da amostra do traço ou no lugar dela (preferência). Também
    aparece no favorito (F34c).
  - Guardar junto do pincel: no `.drawbrush` da F21i, como chunk `ICON`; até lá, PNG em `icons/`
    como as pontas. Sem ícone = amostra do traço, como hoje.
- [ ] **F34c — Favorito na barra de ferramentas.**
  - Arrastar um pincel da paleta para a área livre da barra da esquerda cria um atalho com o ícone
    dele (F34b; sem ícone, uma miniatura do traço).
  - Clicar escolhe a sub-ferramenta e o pincel de uma vez.
  - Arrastar o atalho reordena; botão direito ou arrastar para fora remove.
  - Atalho de teclado opcional pelo registry da F12 ("Favorito 1..N").
  - Guardar nas preferências do usuário (lista de ids de pincel). Pincel apagado: o atalho some.
  - Altura limitada: o que não couber vai para um menu "mais".
- [ ] **F34d — Nome do pincel inteiro na paleta** (pedido do usuário em 2026-12-09; peso P).
  - Hoje o nome sai cortado mesmo com espaço sobrando na célula ("Renda (Fit", "Borrão de"):
    - `BrushPaletteWidget` corta o nome em **10 letras fixas** (`QString::left(10)`);
    - `BrushCellWidget::paintEvent` desenha numa faixa fixa (`QRect(3, 2, w - 16, 12)`) sem
      reticências e sem dica.
  - Fazer:
    - passar o nome inteiro para a célula;
    - cortar pela largura real da célula (`QFontMetrics::elidedText`, com "…" só quando não couber);
    - se a célula for alta o bastante, usar 2 linhas antes de cortar;
    - a altura da faixa vem da métrica da fonte do tema, não de 12 px fixos;
    - nome inteiro na dica (tooltip) ao parar o mouse;
    - recalcular ao redimensionar o painel.
  - Gate: um nome longo aparece inteiro quando cabe, com "…" quando não cabe, e inteiro na dica;
    testado em duas larguras do painel.

**Gate de saída:**
- Arrastar e soltar testado por eventos de mouse, como nos testes de UI de hoje.
- A sub-ferramenta, o ícone e os favoritos sobrevivem a reiniciar o app.
- Pincel sem os campos novos = igual ao de hoje (JSON antigo carrega igual).
- GoldenReplay sem regenerar: nada disso muda o traço.

---

## F36 — Atalhos de conforto pedidos pelo vakim [PLANEJADA]

Pedido do vakim em 2026-12-10, repassado pelo usuário. Três itens pequenos, independentes entre si e
das outras frentes. Só interface: não muda o motor de pincel (I8) nem o formato de arquivo.

**Ponto de partida** (conferido no código em 2026-12-10):
- O Ctrl+T (`TransformTool`) só se move arrastando com o mouse; nenhuma tecla de seta é tratada no
  canvas (`canvas_key_handler.cpp` não tem `Key_Left/Right/Up/Down`).
- `[` e `]` **já** diminuem e aumentam o pincel (`HandleBrushSizeShortcut`, fator 0,85/1,18), mas
  são teclas fixas, fora do registry da F12, e não aparecem na tela de atalhos. Quem não sabe que
  existem não acha; quem usa outro teclado não consegue trocar.
- Alt + clicar no canvas vira conta-gotas (`canvas_pointer_handler.cpp`), com ou sem Ctrl. Hoje
  Ctrl+Alt+arrastar, portanto, **pega cor**.

**Sub-fases** (qualquer ordem):
- [ ] **F36a — Setas movem o que está sendo transformado ou movido** (peso P).
  - As setas **só agem** quando há algo para mover: a transformação (Ctrl+T) ativa, ou a ferramenta
    **Mover** com uma seleção. Sem isso, a seta não faz nada no canvas (decisão de 2026-12-10).
  - Cada toque move **1 pixel do documento** (independe do zoom e da rotação da vista). Segurar
    repete (auto-repeat do teclado). Proposta: Shift + seta = 10 px. Constantes nomeadas.
  - **Ctrl+T**: só translada; não mexe em escala, giro nem distorção já feitos. Enter confirma, Esc
    cancela, como hoje; os toques entram no **mesmo** passo de desfazer da transformação.
  - **Mover**: reaproveitar `CanvasSelectionHandler::MoveActiveLayer` → `MoveTool::Nudge`, que já
    atende os botões "Ajuste Fino (Nudge 1px)" do painel e já envia ao coop. Hoje cada toque vira um
    item de desfazer; medir se segurar a seta enche o histórico (I3) e, se encher, juntar toques
    seguidos num item só.
  - Gate: N toques = arrastar N px (mesmos pixels ao confirmar); sem seleção nem Ctrl+T, a seta não
    muda nada; teste de UI por evento de tecla.
- [ ] **F36b — Atalho para aumentar/diminuir o pincel no registry** (peso P; fecha parte da
  pendência "F12: atalhos fixos do canvas fora do registry").
  - Duas ações novas ("Aumentar pincel", "Diminuir pincel") no registry da F12, com `[`/`]` como
    padrão; aparecem e podem ser trocadas na tela de atalhos.
  - O passo continua **multiplicativo**, mudando aos poucos como hoje (0,85/1,18) (decisão de
    2026-12-10).
  - Conferir no teclado ABNT2 (onde `[`/`]` ficam em outra posição) e no Wine.
  - Gate: trocar o atalho na tela muda o comportamento; o padrão continua `[`/`]`.
- [ ] **F36c — Ctrl+Alt + arrastar muda tamanho e opacidade do pincel** (peso M).
  - **Vertical = tamanho, horizontal = opacidade** (decisão de 2026-12-10).
  - Para qual lado cada eixo aumenta é **escolha do usuário**: uma preferência por eixo (subir ou
    descer aumenta o tamanho; direita ou esquerda aumenta a opacidade), guardada nas preferências.
  - O anel do cursor mostra o tamanho ao vivo, preso no ponto onde o arraste começou, com a
    opacidade indicada junto. Soltar confirma. Não pinta nada.
  - Ctrl+Alt passa a ter prioridade sobre o conta-gotas do Alt; Alt sozinho continua pegando cor.
  - Funciona com mouse e mesa digitalizadora; respeita `kMinBrushSize`/`kMaxBrushSize` e os limites
    da opacidade. O tamanho muda no mesmo ritmo multiplicativo da F36b.
  - Risco: alguns ambientes Linux tomam Ctrl+Alt+arrastar para si. Testar no KDE/Wayland do usuário
    antes de fechar.
  - Gate: teste de UI por eventos (arrastar X px na vertical = tamanho esperado e opacidade igual;
    na horizontal, o contrário; inverter a preferência inverte o sentido; Alt sozinho ainda pega
    cor).

---

## F38 — Visibilidade em grupos aninhados [PLANEJADA]

Bug relatado pelo usuário em 2026-12-11: dá para colocar um grupo dentro de outro, mas **ocultar o
grupo superior não oculta os grupos/camadas dentro dele no canvas**. Peso P/M. É correção de bug,
escopo declarado pelo usuário; não depende das outras frentes.

**Ponto de partida** (conferido no código em 2026-12-11):
- Um grupo é `LayerType::Folder` com filhos ligados por `ParentFolderId()` (`core/layer.hpp`,
  `ui/layers/layer_reorder_handler.cpp`); `FindLayerById` resolve a hierarquia.
- `Renderer::ResolveTileLayers` (`render/renderer.cpp:59–69`) consulta **uma** pasta pai para
  `IsVisible()` e `Opacity()`. Não sobe a cadeia: ocultar um avô não afeta os netos no compositor.
- `CollectVisibleActiveTiles` (`ui/canvas/canvas_render_handler.cpp:135–146`) também olha só o
  `IsVisible()` da própria camada, sem considerar ancestrais — ladrilhos de filhos de um grupo
  oculto podem continuar marcados como ativos.
- `LayerBatchActions::ApplyVisibility` (`ui/layers/layer_batch_actions.cpp:32–37`) muda só o
  `SetVisible` das camadas escolhidas, com histórico (I2); não propaga.
- Já há teste de hierarquia (inclusive um ciclo artificial) em `test_coop_layer_tree.cpp` e de
  visibilidade de pasta em `test_coop_layer_session.cpp`.

**Sub-fases** (nesta ordem):
- [ ] **F38a — Visibilidade efetiva em `core/`.** Helper puro (sem Qt) que caminha
  `ParentFolderId()` até a raiz e considera `IsVisible()` de todos os ancestrais; opacidade
  efetiva = produto das opacidades da cadeia (decisão registrar se isso muda o desenho atual, que
  multiplica só um nível). Conjunto visitado/limite de profundidade para não travar em ciclos.
  Resolver fora de laço de pixel (G1/G1c).
- [ ] **F38b — Aplicar no compositor e no canvas.** `ResolveTileLayers` e
  `CollectVisibleActiveTiles` passam a usar o helper; invalidar o cache de ladrilhos quando um
  grupo muda de visibilidade, para o resultado aparecer na hora.
- [ ] **F38c — Coop e arquivo.** Nenhum campo novo: `.draw`/`.sai2` e as mensagens do coop seguem
  iguais — visibilidade efetiva é derivada da árvore, não transmitida.

**Gate de saída:**
- Árvore A → B → C: ocultar A esconde A, B e C no canvas; mostrar A devolve exatamente os mesmos
  pixels (hash ladrilho a ladrilho, `tests/canvas_pixel_hash.hpp`).
- Ciclo artificial entre pastas não trava e mantém o comportamento atual.
- Undo/Redo do olho do grupo volta tudo num passo (I2/I3); nos dois lados do coop o canvas
  termina igual.
- GoldenReplay sem regenerar; G1/G1c/G2/G3/G3b/G4 vazios, G5 vazio, G6 = 1, G7 sem crescimento.
- Windows/Wine: mesmo resultado do compositor.

---

## F39 — Mover e transformar grupo / várias camadas selecionadas [PLANEJADA]

Pedido do usuário em 2026-12-11: poder **mover, redimensionar e transformar (Ctrl+T) o conteúdo
de um grupo** — e também o das **camadas selecionadas**, já que hoje o Ctrl+T atua só na primeira
selecionada. Peso G. Não depende da F38, mas reaproveita a visibilidade efetiva dela se estiver
pronta.

**Ponto de partida** (conferido no código em 2026-12-11):
- `TransformTool::Begin` (`tools/transform_tool.cpp:46–53`) pega só `canvas.ActiveLayer()` e
  recusa `LayerType::Folder` e Linework; `BeginPastedLayer` (`:72–79`) tem a mesma guarda. O
  confirma/cancela e a transação ficam em `ui/canvas/canvas_selection_handler.cpp:164–211`.
- `MoveTool::Nudge`, usado por `CanvasSelectionHandler::MoveActiveLayer` (`:290–297`), também
  move uma camada por vez.
- A seleção de **pixels** (retângulo/laço) e a seleção de **camadas** (painel, Shift +
  `VisibleLayerIdsInOrder`) são coisas distintas; hoje o Ctrl+T não usa uma lista de camadas.
- Grupo não tem grade própria: os pixels estão nas camadas filhas (`I1`, identidade por
  `Layer::Id()`). F22c já prevê seleção múltipla por id para o liquify; reaproveitar a ideia sem
  depender da F22.
- Um gesto em N camadas precisa virar **um** item de desfazer (I2/I3); o coop precisa de
  mensagem própria para os dois lados chegarem aos mesmos pixels (I8).

**Sub-fases** (nesta ordem):
- [ ] **F39a — Seleção múltipla de camadas.** Lista de `Layer::Id()` compartilhada entre painel e
  canvas; Mover e Ctrl+T passam a consultá-la em vez de só `ActiveLayer()`. A seleção de pixels
  continua limitando a área, quando houver.
- [ ] **F39b — Mover.** Arraste e setas aplicam o mesmo delta a todas as camadas selecionadas e a
  todo o conteúdo recursivo do grupo ativo, sem alterar `ParentFolderId()`; um item de desfazer.
- [ ] **F39c — Ctrl+T conjunto.** Captura das camadas filhas/selecionadas numa imagem temporária,
  transformação única (mover, escalar, girar, inclinar, distorcer, espelhar), confirma num passo
  com Enter e cancela com Esc. Sem segundo compositor (I6) e sem reamostragem repetida.
- [ ] **F39d — Coop e persistência.** Mensagem com os ids e os parâmetros da transformação;
  versão nova no protocolo se o formato mudar. `.draw`/`.sai2` não ganham campo novo: a
  transformação altera pixels das camadas, não a árvore.

**Gate de saída:**
- N camadas selecionadas e grupo com subgrupo: mover N px e transformar com o mesmo gesto gera os
  mesmos pixels da transformação feita camada a camada (comparação por hash). Antes, só a primeira
  selecionada mudava.
- Um gesto = um item de desfazer; `Bytes()` medido; pico de RAM dentro do teto do topo deste
  arquivo.
- Grupo/camada bloqueada ou oculta: comportamento declarado antes da sub-fase. Linework fica de
  fora da primeira versão, como em F8.
- Mesmo resultado no Linux e no Wine; GoldenReplay sem regenerar; G1/G1c/G2/G3/G3b/G4 vazios,
  G5 vazio, G6 = 1, G7 sem crescimento.

**Decisões em aberto (responder antes da F39a):**
1. "Selecionadas" significa as camadas marcadas no painel, o que estiver selecionado no canvas,
   ou as duas? Proposta: as duas, numa lista única de `Layer::Id()`.
2. Subgrupos entram recursivamente? Proposta: sim.
3. Camadas ocultas/bloqueadas dentro do grupo viajam com a transformação? Proposta: ocultas sim
   (para voltarem alinhadas), bloqueadas não.
4. O Ctrl+T transforma o **conteúdo**, mantendo camadas e hierarquia (proposta), ou achata o
   grupo numa camada só?

---

## Pendências herdadas de fases concluídas

Itens que continuam abertos. O contexto de cada um está em [`done.md`](done.md).

- [ ] **Importar brush** (`.sut`, Clip Studio) — peso G. O `.sut` é um arquivo SQLite (tabelas de
  parâmetros + ponta PNG embutida): exige ler SQLite (dependência nova, também no build Windows) e
  mapear parâmetros sem documentação aberta.
- [ ] **F8**: editar 1 nó com área suja ampla custa 104,8 ms; cachear as amostras por traço.
- [ ] **F8**: SelPen/SelErs, Eraser por segmento, mover/transformar Linework.
- [ ] **F1**: seleção fora do Desfazer/Refazer. **Decisão do usuário (2026-12-09): fica fora** — é
  complexo e problemático (e a cópia da seleção custa 4 B/pixel por passo). Não puxar sem pedido.
- [ ] **F12**: atalhos fixos do canvas fora do registry; dicas de tecla da faixa de ferramentas fixas.
- [ ] **F20**: Dedo e Desfoque sobre área vazia alocam ladrilhos e fazem o carimbo inteiro sem mudar
  nenhum pixel.
- [ ] **F23**: teste de sala (coop) de ponta a ponta para o balde.
- [ ] **F29**: arrastar um arquivo para dentro da janela de referência (hoje só "Abrir...").
- [ ] **Mistura de cor**: o dedo pigmento ainda custa ~1,8× o Normal. Próximo: `DecodeMix` em lote
  (SIMD), bit a bit. **Tentativa recusada em 2026-12-09**: memo exato de `DecodeMix` teve ~28% de
  acerto, e o custo de montar a chave comeu o ganho.
- [ ] **Dedo gigante lento**: a memória foi resolvida, mas um traço curto de 5000 px levava 7–40 s na
  última medição.

---

## O que este roadmap **não** inclui

Filtros adicionais, i18n, ORA, 16-bit por canal, o mapeamento para os chunks vetoriais do `.sai2`
(declarado fora da F8d) e **desfazer livre multiusuário** no modo cooperativo (a F14 cobre só desfazer
o próprio último commit). São trabalho linear ou escopo futuro que **não** bloqueia as outras frentes.

> Três restrições valem sempre: mexer em `LayoutSnapshot` (I10 / inviolável 7) só com campo novo no fim
> + versão, mantendo `draw_layout.bin` v1 legível; o valor numérico de `ToolId` é persistido (nunca
> reordenar o enum); e perfis de layout reaproveitam `saveState()`/`restoreState()`, sem serializador novo.
>
> Goldens de pincel só se regeneram com auditoria: causa (commit) + medição antes/depois registradas
> (ver F13/E4 em [`done.md`](done.md)).
