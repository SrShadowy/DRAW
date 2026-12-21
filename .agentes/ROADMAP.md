# ROADMAP — o que falta no DRAW

> Aqui fica o que está **por fazer**, cada frente com o seu **gate de saída** mensurável.
> O que já foi entregue (F0–F20, F23, F26, F28–F30, F35, F37, F38, F47, F49, F50, F53, F62 e outras) está em [`done.md`](done.md);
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

## F21 — Editor de Pincel completo [ENTREGUE — última parte (F21i) em 2026-12-16]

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

- [x] **F21i (resto) (2026-12-16).** Feito em 2026-12-11: pacote `.drawbrushes` no "Importar" e em
  "Exportar Pincéis Personalizados" (ver F21i em `done.md`). Em 2026-12-16: nada mais grava PNG em
  `tips/`/`textures/`. O editor (`ForgetMaskFiles` no lugar de `SaveDrawnMasks`), a importação de
  `.drawbrush`/`.drawbrushes`, a de `.abr`/`.gbr`/`.gih`/`.kpp`/`.bundle` (máscara direto da imagem
  por `BrushTipFromQImage`, sem a ida e volta pelo PNG) e o "Importar Textura" do diálogo antigo
  deixam a máscara só no preset; o `.drawbrush` de cada pincel a guarda. `brush_mask_png.*` saiu (sem
  uso) e `ImportBrushFile` e os `Build*Presets` perderam o parâmetro `tips_dir`. Pincel antigo que
  aponta para um PNG continua abrindo: a migração do `draw_brushes.json` e o JSON ainda leem o
  caminho. Os testes `BrushEditor`, `AbrImport` e `KritaBrushImport` agora conferem que a máscara
  está no preset (igual à de antes) e que nenhum arquivo foi gravado ao lado.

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

## F22 — Liquify suave em várias camadas [F22a–F22d entregues em 2026-12-17; faltam o Wine e a F22e]

Escopo novo pedido pelo usuário em 2026-12-09 ("Smooth multi-layer liquify"). Objetivo: deformar o
desenho com um pincel, sem serrilhar nem borrar a cada passada, movendo **várias camadas juntas** para
linha, cor e sombra continuarem alinhadas.

Independe da F21.

### Ponto de partida (conferido no código em 2026-12-16)

- O que a F22 de 2026-12-09 dava como faltando já existe: o painel de camadas tem seleção múltipla
  e `CollectGestureTargets` (F39a) devolve a ativa, as marcadas e o conteúdo das pastas; o
  histórico junta várias camadas num passo (`HistoryManager::PushCompound`, F39).
- `SparseGrid::ShareTiles` (cópia na escrita) guarda o original de uma camada sem copiar pixel.

### Contrato de qualidade ("suave")

- As pinceladas acumulam um **campo de deslocamento**; os pixels saem sempre do **original**, com uma
  única reamostragem. Passar dez vezes não pode borrar dez vezes.
- O mesmo campo vale para todas as camadas escolhidas.
- Interpolação com alfa pré-multiplicado (I9: armazenamento continua straight), sem halo nas bordas.

### Sub-fases (nesta ordem)

- [x] **F22a — Motor** (2026-12-17; `Program/src/core/liquify/`, sem Qt).
  - `liquify_field`: campo esparso em malha de nós a cada 4 px, em blocos do tamanho de um ladrilho
    (32 KB por bloco); bloco todo zero não existe; a cópia do campo divide os blocos.
  - `liquify_brush`: empurrar, girar (horário e anti-horário), encolher, inflar, restaurar e
    suavizar; tamanho (8 a 2000 px), força, dureza e pressão. Cada carimbo **compõe** com o campo
    que já havia (o desenho empurrado segue o pincel). Só soma, produto, divisão e raiz: o giro usa
    a tangente de meio ângulo, sem seno/cosseno da biblioteca.
  - `liquify_warp` + `liquify_sampling`: reamostragem em inteiros (posição com 8 bits de fração,
    cor pesada pelo alfa), com ladrilhos de origem, seleção e campo resolvidos fora do laço de
    pixel; nó parado copia o pixel do original sem conta. Um lote por evento reparte os ladrilhos
    de todas as camadas entre até 12 threads (OpenMP).
  - `liquify_session`: abre em N camadas (raster desbloqueadas), guarda o original por
    `ShareTiles`, redesenha a área de cada carimbo a partir do original, desfaz gesto a gesto (até
    32), restaura tudo, cancela e aplica como UM passo (`PushCompound`, só ladrilhos que mudaram).
    A **máscara** da camada deforma junto (mesmo campo, mesma interpolação). A **umidade** (F21h)
    também, pelo pixel mais próximo: a célula guarda um relógio, que não se interpola.
  - `HistoryManager::SetBeforeChangeHook` (aditivo): dispara uma vez antes do próximo `Push`,
    `Undo` ou `Redo`. A prévia do liquify fica nas próprias camadas; se outro caminho mexer no
    documento com a sessão aberta, ela grava o passo dela **antes** (`ApplyDetached` redesenha o
    "depois" a partir do original) e a pilha continua na ordem do que aconteceu.
- [x] **F22b — Ferramenta numa camada** (2026-12-17). `ToolId::Liquify` e `ToolCategory::Deform`
  (no fim dos enums), botão na faixa, atalho `tool.liquify` (sem tecla de fábrica), seção
  Propriedades [Liquify] (modo, força, dureza, pressão, Aplicar, Cancelar, Restaurar tudo). O
  tamanho é o do pincel do painel (mesmo slider, anel do cursor, `[` e `]`), como na caneta de
  seleção (`UsesBrushSizeOnly`). `ui/canvas/canvas_liquify_handler.*`: a sessão abre no primeiro
  gesto e fica aberta entre gestos; Enter, trocar de ferramenta ou de documento aplica (um gesto em
  outra camada aplica a sessão anterior e abre outra); Esc cancela; Ctrl+Z volta um gesto; com o ponteiro parado, todos os modos menos Empurrar seguem
  agindo (timer de 33 ms). Respeita seleção, camada bloqueada (não abre) e transparência bloqueada
  (o alfa fica, a cor se move). Em camada Linework ou oculta a ferramenta não age.
- [x] **F22c — Várias camadas** (2026-12-17). Os alvos são os de mover e transformar
  (`CanvasSelectionHandler::GestureTargets`, F39a): a camada ativa, as marcadas no painel e, onde
  uma delas é pasta, tudo o que está dentro (subpastas incluídas). Todas recebem o mesmo campo e a
  sessão aplicada é um passo de desfazer só. Camada bloqueada (ou dentro de pasta bloqueada) e
  Linework ficam de fora; camada oculta dentro do alvo deforma junto, para voltar alinhada. Um
  gesto com outro conjunto de camadas aplica a sessão anterior e abre outra. Sem seleção múltipla
  nova: o painel já tinha (F39).
  - **Escolha "Camadas" no painel da ferramenta** (pedido do usuário, 2026-12-17): "Selecionada /
    grupo" (o de cima, padrão) ou "Todas as visíveis" (`CollectVisibleRasterTargets` em
    `core/layers/layer_tree`: toda raster à mostra e desbloqueada, em qualquer pasta, seja qual
    for a ativa; oculta, bloqueada e Linework de fora). `LiquifyTargets` em
    `core/liquify/liquify_targets.hpp`; a escolha não é gravada entre execuções. Na sala do Draw
    Coop, "Todas as visíveis" só passa se todas forem editáveis por quem deforma.
- [x] **F22d — Coop** (2026-12-17). Sem mensagem nova e **sem mudar o protocolo**: o liquify usa o
  envio de ladrilhos com versão que a sala já tem para balde e mover (`DELTA_SUBMIT`, C4). Os dois
  lados chegam aos mesmos pixels porque os ladrilhos vão prontos, sem depender de recalcular igual
  em outra máquina.
  - **Na sala cada gesto é aplicado ao soltar**, e vai como um delta por camada no mesmo gesto (um
    Ctrl+Z na sala desfaz o gesto inteiro, em todas as camadas). Motivo: a prévia fica no próprio
    documento, e na sala ele é conferido entre os participantes (`LAYER_CHECKSUM`) e, no
    anfitrião, é o documento oficial; sessão aberta entre gestos vazaria a prévia ou pediria
    ressincronização a cada conferência.
  - Regras: todas as camadas do gesto têm de ser editáveis por mim (`allow_stroke`); camada com
    máscara não entra ("Liquify em camada com máscara", a máscara não trafega); a umidade não
    deforma na sala (é do anfitrião e vem com os ladrilhos dele).
  - A sala escreve na camada no meio do gesto (`CanvasLiquifyHandler::RoomChangedTiles`). No
    convidado, `LiquifySession::Rebase` confere ladrilho a ladrilho se a camada ainda mostra a
    prévia; onde não mostra, o que chegou vira o original e a prévia é refeita por cima (cobre a
    confirmação do meu gesto anterior e a tinta de outro participante). No anfitrião a edição do
    outro já foi feita sobre a prévia no documento oficial: o gesto é aplicado ali mesmo.
  - Sessão aberta fora da sala é aplicada antes de a sala começar; recarga do documento da sala
    cancela o gesto em andamento.
- [ ] **F22e — Sessão longa na sala (se fizer falta).** Para o liquify da sala voltar a reamostrar
  sempre do original entre gestos: pausar a conferência de `LAYER_CHECKSUM` das camadas da sessão
  nas duas pontas e, no anfitrião, não deixar a prévia entrar em snapshot nem em commit de outro
  participante. Mexe em `draw_net`; não foi pedido.

### Medições (2026-12-17, build Release, `./build/Desktop_Release/liquify_bench_probe`)

Só o núcleo (carimbar o campo e redesenhar as camadas; compor a tela não entra). Canvas 4000×3000,
cada camada com 2048×2048 px pintados, gesto Empurrar de 60 eventos de 12 px, força 100%. Tempo
médio por evento (pior entre parênteses), antes e depois de repartir os ladrilhos entre threads:

| Camadas | Pincel | Uma thread | Até 12 threads | Aplicar | Passo de desfazer | Pico de RAM |
|---|---|---|---|---|---|---|
| 1 | 100 px | 0,25 ms (0,42) | 0,26 ms (0,63) | 0,8 ms | 4 MB | 25 MB |
| 1 | 500 px | 4,56 ms (5,15) | 1,86 ms (2,70) | 1,8 ms | 9,5 MB | 33 MB |
| 4 | 100 px | 0,95 ms (1,58) | 0,32 ms (0,90) | 2,6 ms | 16 MB | 86 MB |
| 4 | 500 px | 17,84 ms (20,22) | 2,99 ms (3,94) | 6,7 ms | 38 MB | 115 MB |
| 12 | 100 px | 2,67 ms (4,69) | 0,52 ms (2,65) | 8,8 ms | 48 MB | 246 MB |
| 12 | 500 px | 51,91 ms (56,59) | 6,57 ms (9,94) | 19,3 ms | 114 MB | 328 MB |

O campo da sessão ficou entre 0,25 e 0,59 MB. O pico de RAM inclui o documento (16 MB por camada).
**Meta de fluidez proposta** (a confirmar): até 8 ms por evento no núcleo em 12 camadas com pincel
de 500 px. Falta medir o evento inteiro na janela (compor e pintar a tela).

### Gate de saída

- [x] Campo zero = camada idêntica bit a bit; restaurar tudo devolve o original (`Liquify` [2], [4]).
- [ ] Mesmo gesto = mesmos pixels, no Linux e no Wine. No Linux, fixado por hash (`Liquify` [13]);
  **no Wine ainda não rodou** (a suíte do Wine fica para a build de release).
- [x] Uma sessão em N camadas = um item de desfazer, contado em `Bytes()` (`Liquify` [3], [10]; na
  janela, `LiquifyUi` [2] com uma camada e [7] com pasta e camadas marcadas, cada camada igual a
  ela deformada sozinha no núcleo).
- [x] Sala: anfitrião e convidado de verdade chegam aos mesmos pixels, um desfazer volta o gesto
  inteiro, e a escrita da sala no meio do gesto não se perde (`CoopLiquify`, 4 cenários em TCP
  local; `LiquifyUi` [8] com os ganchos da sala; `Liquify` [14] e [15] no núcleo).
- [x] Tempo por evento e pico de RAM medidos (tabela acima). Meta proposta, a confirmar.
- [x] G3 = 0, G4 vazio. G5: nenhum arquivo novo passa de 400 linhas e `canvas_widget.hpp` caiu de
  440 para 429 (segue acima do teto, como antes). G7: `core` 157 → 162, as cinco constantes
  nomeadas de `liquify_brush.hpp` (força padrão, espaçamento, giro, escala e encaixe do restaurar);
  as outras pastas não mudaram.

### Limites declarados (F22a–F22d)

- **Na sala do Draw Coop** cada gesto é reamostrado do resultado do gesto anterior (não há sessão
  entre gestos): muitos gestos seguidos acumulam a suavização que fora da sala não existe. Enter,
  Esc, "Restaurar tudo" e o desfazer gesto a gesto da sessão não têm o que fazer lá; o Ctrl+Z é o
  da sala. Os outros participantes só veem o gesto quando ele é solto (sem prévia ao vivo).
- Na sala, apagar ou preencher a seleção com o gesto de liquify ainda em andamento manda os dois
  para a sala e o segundo pode voltar recusado por conflito (os pixels terminam certos).
- No anfitrião, se outro participante edita a camada no meio do gesto, o gesto é aplicado na hora.
- A lista de camadas da sessão é lida no começo de cada gesto: mudar a pasta ativa ou as camadas
  marcadas com a sessão aberta só vale no gesto seguinte, que aplica a anterior.
- Qualquer outro passo no histórico com a sessão aberta a aplica antes, inclusive ligar ou desligar
  o olho de uma camada. O gesto seguinte abre sessão nova (reamostra do resultado aplicado).
- Salvar ou exportar com a sessão aberta grava a prévia (é o que está nas camadas).
- Refazer um gesto desfeito dentro da sessão não existe; Ctrl+Y com a sessão aberta a aplica.
- As opções do liquify (modo, força, dureza, pressão) não são gravadas: voltam ao padrão ao abrir o
  programa. O tamanho é gravado, como o dos pincéis.
- A malha do campo tem 4 px: pincel menor que 8 px não existe, e o anel do cursor mostra o tamanho
  do slider mesmo abaixo disso.
- Guia, régua e simetria do traço não valem para o liquify.

### Decisões em aberto

Nenhuma. Respondidas pelo usuário em 2026-12-17: camadas Linework **ficam de fora** (como em Mover e
Ctrl+T em grupo) e as camadas são escolhidas **por pasta e por seleção múltipla, as duas**.
A meta de fluidez proposta acima segue a confirmar.

---

## F24–F34 — Recursos de conforto e paridade [PLANEJADAS]

Escopo novo aceito pelo usuário em 2026-12-09. A numeração segue a ordem de prioridade sugerida; não
há dependência obrigatória entre elas. Detalhar sub-fases e gate de saída antes de começar cada uma.

Pesos medidos no código em 2026-12-09 (P < M < G). F33 é só uma ideia para o futuro; as demais têm a
mesma relevância para o usuário: F24 G, F25 M/G (o compositor, o `.draw` e o `.sai2` já tratam
máscara; falta criar, pintar nela, desfazer e coop), F27 M/G, F31 G, F32 G, F34 M.

| Fase | Recurso | O que entrega | Cuidado |
|---|---|---|---|
| [x] F24 | **PSD** (abrir e salvar; a exportação entra na F42e) | Camadas, pastas, modos de mesclagem, opacidade e clipping | Motor sem Qt; arquivo recebido é entrada não confiável; round-trip testado (I10); declarar o que se perde |
| [ ] F25 | **Máscara de camada** (primeira versão, em estado inicial; ver abaixo) | Esconder e revelar sem apagar pixels | Um compositor só (I6); desfazer (I2), `.draw` versionado (I10), coop |
| [x] F27 | **Simetria** (ver F41e) | Espelho vertical, horizontal e radial ao desenhar | Um passo de desfazer por traço; mesmo resultado no replay e no coop (I8) |
| [x] F31 | **Réguas de perspectiva** (ver F41c) | Guias de 1, 2 e 3 pontos que prendem o traço | O ajuste acontece antes do motor de pincel (I8) |
| [ ] F32 | **Camadas de ajuste** | Matiz/saturação, brilho e curvas sem alterar os pixels | Mexe no compositor: medir antes e depois; `.draw` versionado (I10) |
| [x] F34 | **Organizar pincéis e favoritos** (F34a–F34f, pela F40) | Arrastar pincel para outra sub-ferramenta; ícone de identificação; favorito na barra de ferramentas; nome inteiro na paleta | Só UI e preferências: não muda pixels (I8) nem o coop. Ver seção abaixo |
| [ ] F33 | **Timelapse** — *opcional, menor prioridade* | Gravar o processo do desenho | A pessoa já pode gravar a tela. Não descartado; só depois de todas as outras |

### F25 — Máscara de camada [EM ANDAMENTO — primeira versão entregue em 2026-12-12, em estado inicial]

> **Avaliação do usuário (2026-12-13): a máscara está em estado inicial e ainda vai precisar de
> muita edição para ficar boa.** A primeira versão abaixo é ponto de partida, não frente
> encerrada: não tratar a F25 como concluída nem construir sobre ela como se estivesse pronta. O
> que falta ainda não foi listado pelo usuário; os "Limites declarados" abaixo são o mínimo
> conhecido, não a lista completa.

**Decisões do usuário (2026-12-12):**
1. **A máscara guarda quanto esconde** (alfa 0 = nada, 255 = tudo; sem ladrilho = tudo à mostra).
   Antes o compositor lia o alfa como "quanto aparece", mas mover, redimensionar e recortar tratam
   área vazia como zero, o que esconderia faixas ao deslocar. Com a nova leitura a grade da máscara
   segue as regras de qualquer grade esparsa e essas operações ficam certas como estão. É quebra de
   contrato aprovada (classe 4): muda o significado do alfa da máscara no compositor e no `.draw`.
   Nenhum arquivo gravado pelo programa trazia máscara (não havia como criar uma pela tela), então
   não há migração; o layout do `.draw` não mudou (`DRAW_VERSION` segue 1).
2. ~~O pincel esconde e a borracha devolve.~~ **Revisto pelo usuário em 2026-12-15: vale o valor da
   cor, como no Photoshop.** Preto esconde, branco revela e cinza deixa meio à mostra (alvo =
   255 − luminância da cor do pincel). O carimbo leva o alfa da máscara em direção a esse alvo,
   então repetir o traço com a mesma cor não passa do valor dela. A borracha e a cor transparente
   continuam revelando; dedo e desfoque agem sobre o que já está na máscara.
   `brush/brush_tile_stamper_mask.cpp` (`StampTile_MaskValue`, `MaskHideForColor`); teste 4 do
   `LayerMaskUi`. Fita (ribbon) na máscara segue acumulando como preto.

**Entregue:**
- Compositor: `HideRowAlpha` (SSE2 e referência) em `render/blend_row_source.cpp`. Medido antes e
  depois, alternando as duas versões duas vezes (camada de 2048×2048, um trabalhador, melhor de 9,
  três execuções por rodada): com máscara 8,05–8,93 ms antes e 8,22–8,43 ms depois; sem máscara
  1,47–1,87 ms e 1,48–1,63 ms. Dentro do ruído, sem diferença mensurável.
- Núcleo (`core/layer_mask.*`): criar, criar pela seleção (esconde o que está fora), excluir e
  aplicar (grava nos pixels e remove), cada um num item de desfazer. Só camada raster desbloqueada.
- Histórico: o item de ladrilhos ganhou os ladrilhos da máscara e o liga/desliga
  (`old_mask_tiles`/`new_mask_tiles`/`mask_toggle`); `DocumentTransaction::AdoptOldMaskTiles`.
- Motor: `BrushEngine::SetPaintsMask` troca a grade em que o traço escreve (sem tinta molhada nem
  trava de transparência). Desligado, o caminho é o de antes (GoldenReplay sem regenerar).
- Canvas: o traço pinta na máscara quando a camada ativa está com o alvo nela
  (`Layer::PaintsOnMask`, estado de edição que não vai para o arquivo). Vale para a reta com Shift
  e para as cópias da simetria.
- Painel de camadas: botão da máscara na linha (clicar alterna entre pintar nela e nos pixels) e,
  no menu de contexto, Criar Máscara, Criar Máscara da Seleção, Pintar na Máscara, Aplicar e
  Excluir.
- Correções que a máscara tornou alcançáveis: o desfazer do **Mover** devolve a máscara; **mesclar
  abaixo** leva em conta as máscaras das duas camadas e a que sobra fica sem máscara; o
  **conta-gotas** não lê o que a máscara esconde.
- Testes: `LayerMask` (núcleo) e `LayerMaskUi` (janela real por eventos). CTest 100/100.

**Limites declarados:**
- **Em sala do Draw Coop a máscara não vale**: criar, excluir, aplicar e pintar nela avisam e não
  executam (a máscara não trafega). Falta mensagem própria.
- ~~O Ctrl+T não transforma a máscara~~ — **corrigido em 2026-12-15** (ver "Ctrl+T e Mover" nas
  pendências). Durante o gesto a prévia mostra os pixels sem a máscara; só ao confirmar ela volta.
- Ainda não há como **ver a máscara em cinza**, nem miniatura dela, nem a paleta virar tons de
  cinza ao pintar nela: a pessoa escolhe preto, branco ou cinza na roda de cores normal.
- Balde, degradê, preencher e limpar seleção sempre agem nos pixels, mesmo com o alvo na máscara.
- Sem desativar a máscara por um instante, sem miniatura dela (o botão é um ícone) e sem máscara
  em pasta ou em Linework.
- Ao pintar na máscara não há forma automática (F26).
- `.sai2` continua sem máscara (aviso ao salvar). Um build antigo que abra um `.draw` novo com
  máscara a mostra invertida.

**Estado conferido no código em 2026-12-12:**
- **F27 e F31 entregues** pela F41e e pela F41c (simetria local e guias de perspectiva). Da
  simetria ficam o coop e o replay, na F41f.
- **F24: leitor e gravador de PSD entregues (2026-12-14).** `io/psd_reader.*`,
  `psd_layer_parser.*`, `psd_channel_decoder.*`: RGB, cinza, indexado, CMYK e bitmap em 1/8/16
  bits; RAW, PackBits, ZIP e ZIP com predição; camadas, pastas (`lsct`), nome Unicode (`luni`),
  opacidade, recorte, visibilidade, trava de transparência, máscara (com cor padrão) e imagem
  achatada quando não há camadas. Teste `PsdReader` (conjunto `FileReaders`).
  **Revisão de 2026-12-14** (medida com PSD gerado a partir de ilustração, 2700×4800, 13 registros,
  104 MB, e sintético 5000×5000 com 10 camadas; pixels dentro do canvas conferidos por hash):
  - pixels e máscaras escritos por trecho de linha dentro do ladrilho (antes `SetPixel` por pixel;
    a máscara com cor padrão 0 enchia o canvas inteiro pixel a pixel): 751 → 414 ms e
    2070 → 901 ms, mesmos hashes;
  - camada que passa da borda é recortada ao canvas (antes criava ladrilhos fora: 12 e 64);
  - 16 bits: as camadas vêm do bloco `Lr16` (antes só a imagem achatada abria); o arquivo de
    16 bits abre com os mesmos hashes do de 8 bits;
  - seção de camadas corrompida no meio abre a imagem achatada com aviso no log (antes abria as
    camadas pela metade);
  - `lumi` (Luminosidade do Photoshop) abre como Normal; o `Luminosity` do DRAW é Adição e
    continua recebendo `lddg`.
  - arquivo grande: o PSD é mapeado na memória (`io/mapped_file.*`, mmap / MapViewOfFile) em vez
    de copiado, e saiu o teto de 512 MB (784 MB: antes `CorruptedData`, agora 11 camadas em
    608 ms); o teto de 256 MB por canal virou o limite do formato (30000² em 16 bits) com conferência
    do que o arquivo de fato guarda (ZIP ≤ 1032:1, PackBits ≤ 64:1, cru presente), para arquivo
    forjado não pedir gigabytes (camada 11600² de 16 bits: antes abria vazia, agora com pixels);
    o ZIP descomprime direto do mapeamento. Os 4 arquivos de antes: mesmos hashes, 5–20% mais
    rápidos. Limite: arquivo encurtado por outro programa durante a leitura derruba o processo no
    Linux (SIGBUS).
  - PSD vindo do SAI (2026-12-14), medido contra a imagem achatada que o próprio arquivo grava
    (erro médio por canal, 0..255, em 11 PSDs de ilustradora; arquivos só locais, fora do repo):
    o SAI grava a opacidade no bloco `iOpa` (preenchimento) e deixa a do registro em 100%, e o
    Shade/Shine dele sai como Luz linear (`lLit`), que o DRAW não tinha. Agora: `iOpa` lido (a
    opacidade da camada é o produto das duas); modo novo `BlendMode::LinearLight` (no fim do enum,
    o valor vai no `.draw`); Adição, Sombra, Subexposição e Luz linear com a opacidade antes do
    corte (`BlendMath::CompositeFadeThenClamp`), que é como o SAI e o preenchimento do Photoshop
    fazem; a Sombra virou Queimar linear (`lbrn`, o Shade do SAI). Lainuura 50,4 → 0,37; Simon
    Archer 8,4 → 0,25; Arillyth 10,6 → 0,21; Britte 3,7 → 0,38; 9 dos 11 abaixo de 0,4 (p99 ≤ 2).
    Velocidade da mistura igual ou melhor (256², opacidade 0,6: Adição 0,109 → 0,106 ms, Sombra
    0,133 → 0,116, Subexposição 0,168 → 0,144; Multiplicar, controle, 0,116 nos dois). Muda o
    resultado das camadas Sombra/Adição/Subexposição translúcidas dos `.draw` já salvos.
    Modo novo `BlendMode::Hue` (Matiz, `hue ` no PSD, `hue` no `.kra`): a matiz da camada com a
    saturação e a luminância do fundo (SetSat/SetLum/ClipColor do PDF), trocando a cor da origem e
    mesclando como o Normal, no mesmo esquema do modo Cor (`blend_row_recolor.cpp`, SSE2 igual à
    referência bit a bit). Lilim 32,35 → 0,12.
  - **Gravador** (2026-12-14): `io/psd_writer.*` (cabeçalho, DPI, imagem achatada),
    `psd_layer_writer.*` (ordem da árvore, canais em PackBits, tamanhos regravados depois) e
    `psd_layer_record_writer.*` (registro, nome Pascal + `luni`, `iOpa`, `lsct`, máscara); constantes
    comuns em `psd_format.hpp`. RGB 8 bits, pastas como no Photoshop (marcador, filhas, registro
    `pass`), modos de luz com a opacidade no `iOpa` (o par do que o leitor faz), máscara invertida
    (no PSD 255 = à mostra), retângulo de cada camada justo ao conteúdo e recortado ao canvas,
    imagem achatada com alfa e sem papel, montada faixa a faixa (memória de uma faixa de ladrilhos).
    Aviso antes de salvar (`ui/document/save_format_warnings.*`): Linework, Binário, Cor da Camada,
    papel não branco; lado > 30000 px recusado. "Salvar" de documento aberto de `.kra`/`.sai`/`.webp`
    vai para o "Salvar como" (antes gravava `.draw` com o nome do original) e o `FileManager`
    recusa gravar com essas extensões. Medido: os 11 PSDs de ilustradora abrem → salvam → reabrem
    com 0 camadas diferentes (pixels, nome, modo, opacidade, visibilidade, recorte, trava, pasta) e
    a mesma composição; a imagem achatada gravada é igual à composição (erro 0); 0,6–1,5 s por
    arquivo (Lainuura 3670×4500, 11 camadas: 540 ms, 76 MB contra 78 MB do original). Conferido
    fora do DRAW: ImageMagick e PIL leem os arquivos; o Krita monta o documento de teste (pastas
    aninhadas, máscara, pasta oculta) igual à imagem achatada do DRAW, menos a camada Binária (vai
    como Normal, com aviso). Teste `PsdWriter` (conjunto `FileReaders`).
  **Falta:** PSB (versão 2, recusado como versão não suportada); canal que falha ao decodificar
  deixa a camada vazia sem aviso; 16 bits reduzidos pelo byte alto (sem arredondar); recorte em cima de pasta (o "Sylvanas"
  fica com 1,8); efeitos de camada e camadas de ajuste não
  existem; o gravador não grava 16 bits, efeitos nem a cor do papel.
- **F32 e F33 não começaram.** Não há camada de ajuste nem timelapse. A F25 teve a primeira versão
  entregue (acima), ainda em estado inicial.
- **F34 entregue** (F34a–F34f): ver o estado em cada sub-fase abaixo; resta o extra opcional de desenhar o ícone no mini-canvas do editor.

### F34 — Organizar pincéis e favoritos [ENTREGUE — F34a–F34f; resta um extra opcional]

Pedido do usuário em 2026-12-09, com um print da paleta mostrando setas dos pincéis para os ícones
da barra de ferramentas da esquerda. Peso: M. Só interface e preferências: não muda pixels (I8),
não entra no undo (I2) nem no coop. A F40 amplia esta frente com biblioteca, busca, tags e prévia em
escala; a F34 continua sendo o primeiro passo barato.

**Ponto de partida** (conferido no código em 2026-12-09):
- Os pincéis criados e importados aparecem só na sub-ferramenta **Pincel**
  (`BrushPaletteWidget`, `ToolCategory::Brush`).
- O `BrushPreset::category` é só um texto ("Pintura", "Custom"...) e não decide em qual
  sub-ferramenta o pincel aparece.
- O ícone da célula é a amostra do traço (`BrushIconFactory::GetPresetIcon`).
- A barra da esquerda (`ToolStripWidget`) só tem as ferramentas fixas.

**Sub-fases** (nesta ordem):
- [x] **F34a — Mover para outra sub-ferramenta** (2026-12-19). O campo `tool_category` e o combo
  "Sub-ferramenta" do editor já vinham da F40; faltava o arraste.
  - *Entregue:* a célula de um preset inicia um `QDrag` com o **id estável** num MIME próprio
    (`application/x-draw-brush-preset-id`, em `ui/brush/brush_preset_drag.hpp`); a faixa aceita o
    drop (`setAcceptDrops(true)`) e `BrushPaletteWidget::MovePresetToCategory` muda só o tópico,
    mostra a sub-ferramenta nova e seleciona o pincel — os parâmetros do traço ficam como estavam.
    Soltar sobre outra célula da **mesma** sub-ferramenta reordena por
    `BrushManager::MovePreset(from, to, before)` (metade esquerda/direita da célula escolhe antes/
    depois), e a ordem vai em `palette_order.json`. O índice é só posição; a identidade é o id (I1).
    A grade é reconstruída no turno seguinte ao evento, para não apagar o widget de origem durante
    o drop.
  - *Gate:* `BrushOrganization` [9]/[10] com eventos de drop sintéticos — o tópico e a ordem mudam,
    tópicos diferentes não se misturam, botão que não hospeda preset recusa e os dois sobrevivem a
    `LoadFromDisk()`; GoldenReplay sem regenerar; CTest 58/58; G1/G1c/G2/G3/G3b/G4 vazios, G5 sem
    arquivo novo acima de 400, G6 = 1, G7 igual ao HEAD.
  - *Limitações:* o gesto real do `QDrag` não é automatizado (`exec()` abre um loop modal): o teste
    cobre o MIME e o drop. Presets **embutidos** não são gravados em disco — o editor já tinha essa
    limitação —, então trocar o tópico de um embutido vale só na sessão; em pincéis personalizados
    a mudança persiste.
- [x] **F34b — Ícone de identificação** (2026-12-20). Opcional por pincel; não é a ponta e não
  pinta.
  - *Entregue:* campo `icon_key` no preset (chave estável, teto de 32 caracteres), gravado no META
    do `.drawbrush`; ausente = amostra do traço, como hoje. Combo "Ícone" no editor com os ícones do
    tema já existentes (pincel, caneta, lápis, aerógrafo, borrão, borracha, aquarela, balde,
    varinha e liquify — tabela em `ui/brush/brush_icon_options.hpp`). `BrushIconFactory::GetPresetIcon`
    devolve o ícone escolhido no lugar da amostra; chave desconhecida cai na amostra. O `.drawbrush`
    antigo abre igual, e a troca de ícone regrava o arquivo (a chave entra no hash de conteúdo).
    Gate: `BrushOrganization` [2]/[3]/[11] (JSON, arquivo e editor + ícone renderizado) e 58/58.
  - *Entregue (imagem própria):* o combo mostra a arte de verdade (não só o nome) e o fim da lista
    tem "Importar imagem...". A imagem escolhida (PNG/JPG/BMP/GIF/SVG, teto de 256 KB em
    `kBrushPresetMaxIconBytes`) vai **crua** no chunk `ICON` do `.drawbrush` (`BrushPreset::icon_image`),
    não no META; o hash de conteúdo a inclui, então trocar a imagem regrava o arquivo. Chave do tema
    e imagem são exclusivas: escolher uma limpa a outra, e numa leitura em que as duas vierem, a
    chave ganha. `GetPresetIcon` desenha raster (reduzido com suavização) ou SVG (`QSvgRenderer`)
    num cache por conteúdo (32 px, 64 entradas). A paleta e os favoritos herdam o ícone.
    Gate: `BrushOrganization` [11] estendido (bytes ida e volta no `.drawbrush`, imagem inválida
    recusada, chave com prioridade, editor abrindo em "Imagem importada" e teto recusando o arquivo).
  - *Falta da especificação original:* desenhar no mini-canvas do editor e a preferência
    "ao lado / no lugar" da amostra.
- [x] **F34c — Favorito na barra de ferramentas** (2026-12-20).
  - Arrastar um pincel da paleta para a área livre da barra da esquerda cria um atalho com o ícone
    dele (F34b; sem ícone, uma miniatura do traço).
  - Clicar escolhe a sub-ferramenta e o pincel de uma vez.
  - Arrastar o atalho reordena; botão direito ou arrastar para fora remove.
  - Atalho de teclado opcional pelo registry da F12 ("Favorito 1..N").
  - Guardar nas preferências do usuário (lista de ids de pincel). Pincel apagado: o atalho some.
  - Altura limitada: o que não couber vai para um menu "mais".
  - *Entregue:* arrastar um pincel da paleta para a área livre cria (ou move para o fim) o atalho;
    soltar sobre um botão fixo de categoria mantém a F34a, e botão fixo que não hospeda pincel
    (navegação) recusa. O atalho usa `BrushIconFactory::GetPresetIcon` (F34b) e o clique chama
    `BrushPaletteWidget::SelectPresetById` — tópico + pincel + painel num caminho só. Arrastar um
    atalho sobre outro reordena (metade de cima/baixo = antes/depois); botão direito remove na
    hora; arrastar para fora (`QDrag::exec` devolve `Qt::IgnoreAction`) remove. Pincel apagado ou
    renomeado: `BrushPaletteWidget::presetsChanged` (criar, importar, duplicar, excluir) e
    `brushPresetModified` avisam a faixa, que poda ou relê nome/ícone. A lista é de **ids estáveis**
    (I1) num apêndice novo no FIM do `settings.bin` (`DRAWFAV1`, teto de 32 ids × 128 bytes,
    saneado: vazio/repetido/longo cai fora); `UserSettingsStore::SetFavoritePresets` grava com o
    mesmo debounce dos recentes e um build anterior ignora os bytes extras. Altura curta: o que não
    cabe fica num botão "…" com menu, e o container (`minimumSizeHint` zero) encolhe sem ditar a
    altura mínima da faixa.
  - *Gate:* `BrushFavorites` (7 verificações: ida e volta no `settings.bin` + arquivo antigo sem o
    apêndice + saneamento, `UserSettingsStore`, drop na área livre e clique escolhendo categoria e
    pincel, reordenar, remover por botão direito e pela API, poda de pincel apagado, menu "mais" em
    duas alturas); `BrushUi` e `ToolsUi` verdes; CTest 58/58 em Debug e Release; GoldenReplay sem
    regenerar; G5 sem arquivo acima de 400; G7 sem crescer.
  - *Limitações:* o gesto real do `QDrag` não é automatizado (`exec()` abre um loop modal): o teste
    cobre o MIME, o drop e os caminhos de clique/remover. Os atalhos opcionais de teclado
    "Favorito 1..N" (F12) ficaram para depois — o registry da F12 não tem ação por posição.
- [x] **F34d — Nome do pincel inteiro na paleta** (pedido do usuário em 2026-12-09; peso P).
  **Entregue em 2026-12-14.** `BrushCellLabelLines` (`ui/brush/brush_cell_widget.*`) monta o nome
  em 1 ou 2 linhas: inteiro numa linha quando cabe; senão quebra na palavra (ou no caractere, se a
  primeira palavra não cabe) e usa a 2ª linha quando a altura da célula comporta, com "…" só no
  que sobrar. A 2ª linha desvia do ícone do canto; a altura da linha vem de `QFontMetrics`
  (`height`/`lineSpacing`), não mais de 12 px fixos. Recalcula a cada pintura (redimensionar o
  painel já refaz). No tema padrão (célula de 29 px, fonte 7 pt) cabem as 2 linhas. Teste
  `TestCellLabelLines` em `BrushOrganization` (duas larguras e duas alturas); conferido em imagem
  da célula em 80/120/180 px.
  - *Estado anterior (2026-12-12):* o nome inteiro já chegava à célula, cortado pela largura real
    com reticências e com a dica.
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
- [x] **F34e — Uma lista só na barra, reordenável** (pedido do usuário em 2026-12-20, com print da
  barra da esquerda; peso M).
  - Arrastar qualquer botão da faixa para cima/baixo reordena; ferramentas fixas e atalhos de
    pincel ficam na **mesma lista**, então um atalho pode ficar entre duas fixas.
  - A ordem sobrevive a reiniciar o app; a barra nunca perde uma ferramenta fixa.
  - *Entregue:* modelo único `ToolStripEntry` (`ui/tool_panels/tool_strip_order.*`): fixa = categoria
    (id estável `ToolCategoryStorageId`, nunca índice), atalho = id do preset. A tabela
    `kStripFixedTools` é a ordem de fábrica. `ToolStripWidget::SetOrder` normaliza (repetidas e
    categorias desconhecidas caem, fixas ausentes entram no fim) e `Order()` devolve a lista
    exibida. O arraste usa um MIME próprio (`application/x-draw-tool-strip-entry`); um atalho leva
    também o id do preset, então soltar na paleta continua valendo. O drop escolhe a posição pela
    metade de cima/baixo do botão sob o cursor. Soltar um pincel **da paleta** sobre uma categoria
    mantém a F34a (muda a sub-ferramenta); sobre a área livre ou um atalho, cria/reordena. A ordem
    é gravada num apêndice novo no FIM do `settings.bin` (`DRAWSTR1`, teto de 64 entradas × 128
    bytes, CRC, saneado; `UserSettingsStore::SetStripOrder` com o mesmo debounce), **depois** do
    `DRAWFAV1` da F34c — que continua guardando só a lista de atalhos. Um `settings.bin` só com a
    F34c (sem `DRAWSTR1`) abre com os atalhos depois das fixas. Altura curta: só os atalhos entram
    no menu "…" (os últimos na ordem dos atalhos); as fixas ficam sempre, e `minimumSizeHint()`
    conta só as fixas visíveis para a faixa poder encolher.
  - *Gate:* `BrushFavorites` (12 verificações: as 7 da F34c + ordem ida e volta/saneamento no
    `settings.bin`, `UserSettingsStore`, atalho intercalado + arrastar fixa e atalho, upgrade da
    F34c, normalização do clone); `BrushUi` e `ToolsUi` verdes; CTest 58/58 em Debug e Release;
    GoldenReplay sem regenerar; G5 sem arquivo acima de 400; G7 sem crescer.
  - *Limitações:* o gesto real do `QDrag` não é automatizado (`exec()` abre um loop modal): o teste
    manda o MIME e o drop sintéticos. Arrastar uma fixa para fora da janela não faz nada (só
    atalho some).
- [x] **F34f — Menu do atalho e aba "Barra de ferramentas"** (pedido do usuário em 2026-12-20;
  peso P). O botão direito de um atalho abre um menu (em vez de remover na hora) e o editor de
  pincel ganha uma aba para o ícone e o atalho de teclado.
  - *Entregue:* `ToolStripWidget::CreateFavoriteMenu` monta "Configurações do Pincel..." (abre o
    editor pelo mesmo caminho da paleta: `BrushPaletteWidget::EditPresetById` ->
    `OpenPresetEditor`) e "Remover pincel da barra de ferramentas". O menu abre com `popup`
    (sem loop modal próprio) e o arrastar para fora continua removendo. No editor, a aba "Barra de
    ferramentas" reúne o combo de ícone (antes no cabeçalho) e um `QKeySequenceEdit`; o campo
    `toolbar_shortcut` (PortableText, teto de 64 caracteres) vai no META do `.drawbrush`, então um
    arquivo antigo abre sem atalho. O atalho é recusado se for Tab/Espaço, se já for uma ação do
    app (padrões de fábrica do `ShortcutRegistry`) ou se já pertencer a outro pincel; "Duplicar"
    limpa o atalho da cópia. A faixa cria um `QShortcut` (contexto de janela) por favorito com
    atalho, recriado a cada mudança, e ele dispara `favoriteSelected` (mesmo caminho do clique) —
    vale enquanto o pincel estiver na barra.
  - *Gate:* `BrushFavorites` [5] (o botão direito abre o menu e não remove; as duas ações fazem o
    que prometem) e [13] (atalho no JSON + teto, campo na aba, disparo pelo `QShortcut`);
    `BrushUi`/`ToolsUi`/`BrushEditor` verdes; CTest 58/58 em Debug e Release; GoldenReplay sem
    regenerar; G5 sem arquivo acima de 400; G7 sem crescer.
  - *Limitações:* conflito com um atalho do app que o usuário tenha remapeado nas Preferências
    (F12) não é detectado no editor (só os padrões de fábrica): a combinação pode ficar ambígua.
    Atalhos só valem para pincéis presentes na barra; não há "Favorito 1..N".
**Gate de saída:**
- Arrastar e soltar testado por eventos de mouse, como nos testes de UI de hoje.
- A sub-ferramenta, o ícone e os favoritos sobrevivem a reiniciar o app.
- Pincel sem os campos novos = igual ao de hoje (JSON antigo carrega igual).
- GoldenReplay sem regenerar: nada disso muda o traço.

---

## F36 — Atalhos de conforto pedidos pelo vakim [EM ANDAMENTO — código entregue; faltam as conferências abaixo]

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
- [x] **F36a — Setas movem o que está sendo transformado ou movido** (peso P).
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
  - *Entregue (conferido em 2026-12-12):* ações `Nudge*` no registry (1 px; Shift = 10 px,
    `kNudgeStepPx`/`kNudgeLargeStepPx`), `CanvasKeyHandler::Nudge` e `TransformTool::Nudge`; testes
    em `ShortcutsUi` (teste 6), `ShortcutRegistry` (teste 10) e `ToolsSuite` (teste 5). **Escopo
    diferente do planejado:** com Mover a seta desloca a camada mesmo sem seleção, e com ferramenta
    de seleção desloca só o contorno (ficha `agents/12`).
  - *Pendente:* (1) medir se segurar a seta com Mover enche o histórico (cada toque ainda é um item
    que copia os ladrilhos da camada); (2) o teste do Ctrl+T confere a caixa, não os pixels depois
    de confirmar.
  - *Resolvido (2026-12-12):* `ShortcutsUi` falhava de vez em quando (3 em 10 execuções) em
    "cancelar a transformação devolve os mesmos pixels": o cancelar recolava uma imagem
    premultiplicada, que arredonda a borda semitransparente, e o resultado dependia do tamanho de
    caneta gravado, que o próprio teste muda a cada execução. `TransformTool::Cancel` agora devolve
    os ladrilhos guardados no `Begin`, byte a byte (teste em `ToolsSuite`); 20 execuções seguidas
    de `ShortcutsUi` passaram.
- [x] **F36b — Atalho para aumentar/diminuir o pincel no registry** (peso P; fecha parte da
  pendência "F12: atalhos fixos do canvas fora do registry").
  - Duas ações novas ("Aumentar pincel", "Diminuir pincel") no registry da F12, com `[`/`]` como
    padrão; aparecem e podem ser trocadas na tela de atalhos.
  - O passo continua **multiplicativo**, mudando aos poucos como hoje (0,85/1,18) (decisão de
    2026-12-10).
  - Conferir no teclado ABNT2 (onde `[`/`]` ficam em outra posição) e no Wine.
  - Gate: trocar o atalho na tela muda o comportamento; o padrão continua `[`/`]`.
  - *Entregue (conferido em 2026-12-12):* `BrushSizeDown`/`BrushSizeUp` no registry com `[`/`]`
    e o mesmo passo; vieram junto dureza (`Shift+[`/`Shift+]`) e densidade (`1`…`0`).
    *Pendente:* conferir no teclado ABNT2 e no Wine.
- [x] **F36c — Ctrl+Alt + arrastar muda tamanho e opacidade do pincel** (peso M).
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
  - *Entregue (2026-12-12):* `CanvasBrushDragHandler` (`ui/canvas/canvas_brush_drag_handler.*`),
    modo `NavMode::BrushAdjust`. "Opacidade" é a **densidade** do pincel (`BrushParams::density`, a
    mesma das teclas `1`…`0`). Tamanho: 20 px de tela = um passo de `]` (×1,18), contínuo; densidade:
    0,5% por px. Folga de 4 px por eixo, para a mão tremendo num eixo não mexer no outro. O anel fica
    no ponto inicial com "N px · densidade N%" ao lado. Sentido de cada eixo em Preferências →
    Teclas e caneta, gravado no anexo de entrada do `settings.bin` (v2; o v1 ainda é lido). Só vale
    com ferramenta de pincel e fora da transformação; nas demais o Alt segue conta-gotas. Teste
    `BrushDragUi` (mouse e caneta). CTest 96/96.
  - *Decisão:* Ctrl+Alt é **fixo** — a tabela de modificadoras da F48 guarda uma tecla por função e
    não expressa combinação (declarado com `// shortcut:` no handler).
  - *Pendente:* testar no KDE/Wayland do usuário e no Windows/Wine. No Windows o AltGr chega como
    Ctrl+Alt: AltGr + arrastar também ajusta o pincel.

---

## F39 — Mover e transformar grupo / várias camadas selecionadas [ENTREGUE — F39a, F39b e F39c em 2026-12-13; F39d (coop) em 2026-12-16]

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
- [x] **F39a — Seleção múltipla de camadas.** Lista de `Layer::Id()` compartilhada entre painel e
  canvas; Mover e Ctrl+T passam a consultá-la em vez de só `ActiveLayer()`. A seleção de pixels
  continua limitando a área, quando houver.
- [x] **F39b — Mover.** Arraste e setas aplicam o mesmo delta a todas as camadas selecionadas e a
  todo o conteúdo recursivo do grupo ativo, sem alterar `ParentFolderId()`; um item de desfazer.
- [x] **F39c — Ctrl+T conjunto.** Captura da região de **cada** camada alvo numa imagem temporária
  própria; a **mesma** matriz (mover, escalar, girar, inclinar, distorcer, espelhar) é aplicada a
  todas, e o gizmo desenha os limites combinados. Confirma num passo com Enter e cancela com Esc,
  gravando cada imagem na sua camada. Sem segundo compositor (I6), sem achatar camadas e uma
  reamostragem por confirmação.
- [x] **F39d — Coop e persistência (2026-12-16).** Sem mensagem nova: cada camada do gesto vai como
  um DELTA_SUBMIT (CAS), como o gesto de uma camada já ia. O gesto só começa se quem o faz pode
  editar **todas** as camadas e nenhuma tem máscara (a máscara não trafega). O Ctrl+Z da sala
  desfaz o gesto **inteiro**: `CoopUndoUnits` (`net/coop_undo_units.hpp`) agrupa os seqs dos commits
  do mesmo gesto no lado de quem o fez (convidado na `CoopReplica`, anfitrião no `CoopHost`), e o
  desfazer manda um UNDO_REQUEST por seq. Os desfazeres viram um gesto só de refazer. O protocolo não
  muda (cada pedido continua apontando um seq). Limite: se outra pessoa mexer numa das camadas, o
  desfazer dela é recusado (CAS) e o das outras vale. `.draw`/`.sai2` sem campo novo. Testes
  `CoopGroupGesture` (convidado, anfitrião, dois gestos = dois passos) e `CoopEditUi` [6] (mover em
  grupo manda um delta por camada marcado como o mesmo gesto; com camada alheia, nada se move).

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

**Decisões (2026-12-12):**
1. **Alvos = camadas selecionadas no painel + subárvore do grupo da camada ativa** (união,
   deduplicada por `Layer::Id()`); sem seleção múltipla, cai na camada ativa como hoje.
2. **Subgrupos entram recursivamente.**
3. **Ctrl+T pelo caminho A:** mesma matriz por camada, uma imagem temporária por camada, gizmo
   sobre os limites combinados; as camadas continuam separadas, não achata.
4. **Um item composto de desfazer** para o gesto inteiro (tiles/máscara/umidade por camada +
   seleção antes/depois), no molde do `CropCanvasData`; **não** N itens.
5. **Mover:** mesmo delta em todas as camadas alvo, sem alterar `ParentFolderId()`; um undo.
6. **Coop:** mensagem com os ids e o delta/matriz; sobe a versão do protocolo só se o formato
   mudar. A transformação altera pixels, não a árvore, então `.draw`/`.sai2` não ganham campo.
7. **A opção C (nó de transformação não destrutivo) fica adiada** — escopo completo na subseção
   abaixo, só para revisão e planejamento.

**Entregue em 2026-12-13 (F39a–F39c):**
- **Alvos** (`CollectGestureTargets`, `core/layer_tree.*`): a camada ativa e as marcadas no painel;
  onde uma delas é grupo, entra tudo o que está dentro. O canvas lê a seleção do painel por
  `CanvasSelectionHandler::SetLayerSelectionProvider`. Só a camada ativa = o caminho de sempre.
- **Um passo de desfazer por gesto**: `HistoryType::Compound` (partes desfeitas de trás para a
  frente) e `HistoryManager::BeginBatch/EndBatch`. `DocumentTransaction::Commit` passou a empilhar
  **um** passo mesmo quando a transação toca várias camadas (antes, um por camada).
- **Mover** (`tools/move_tool.*`): arraste e setas aplicam o mesmo deslocamento a todos os alvos,
  com máscara e umidade; `ParentFolderId()` não muda.
- **Ctrl+T** (`tools/transform_tool_group.cpp`): o quadro cobre a seleção ou a união do conteúdo;
  a prévia é a composição dos alvos (`Renderer::ComposeTileStraight`, sem segundo compositor); no
  Confirm cada camada é restaurada, capturada, transformada com a MESMA matriz e gravada de volta
  (o mesmo caminho da transformação de uma camada). A imagem de cada camada não fica guardada
  durante o gesto: a memória extra é uma prévia mais os ladrilhos de antes, que o desfazer já
  precisa.
- Teste `GroupGesturesUi`: Ctrl+T no grupo gera os mesmos bytes da transformação feita camada a
  camada com a mesma seleção; um passo de desfazer; Esc devolve tudo; seleção do painel na janela
  real. CTest 104/104; G1/G1c/G3/G3b vazios, G6 = 1, G7 sem crescimento.

**Decisões tomadas na entrega (eram as propostas em aberto):**
- Camada **oculta** dentro do alvo viaja junto; **bloqueada**, ou dentro de grupo bloqueado, fica.
- **Linework** fica de fora de mover e de transformar em grupo nesta versão.
- Ordem de aplicação de baixo para cima; camada sem conteúdo na área do gesto não muda.

**Limites declarados:**
- **Coop (F39d)**: entregue em 2026-12-16 (ver o item F39d acima).
- **Máscara e umidade não acompanham o Ctrl+T** (já era assim com uma camada); no Mover acompanham.
- `Bytes()` do passo composto soma as partes, mas o pico de memória de um gesto grande não foi
  medido. Windows/Wine não rodado.
- `ui/canvas/canvas_widget.hpp` ganhou 1 linha (440; já estava acima do teto de 400 antes).

**Em aberto (responder antes da F39d):**
- Camadas **ocultas** dentro do alvo: viajam (para voltarem alinhadas) ou são puladas? Proposta:
  viajam; **bloqueadas** ficam de fora. *(decidido acima; fica o registro da pergunta)*
- **Linework:** mover = transladar nós (proposta); escalar/girar fica para depois, como na
  pendência da F8.
- **Ordem de aplicação** (de baixo para cima) e o que fazer quando a seleção de pixels não toca
  o conteúdo de uma das camadas.

### Alternativa adiada — nó de transformação não destrutivo (escopo para revisão)

> **Não faz parte da F39 e não será implementado agora.** Registrado em 2026-12-12 a pedido do
> usuário, para revisão e planejamento. Só vira frente (com número próprio) depois de decisão
> explícita; a F39 entrega o **caminho A**.

**O que é.** Em vez de reamostrar os pixels no Enter, guardar uma **matriz de transformação** por
camada (ou por grupo) e aplicá-la na hora de compor. O Ctrl+T vira um nó vivo: arrastar, girar e
escalar mudam só a matriz; os pixels originais ficam intactos até um "aplicar/achatar" explícito
(ou até exportar). É o análogo da *Transform Mask* do Krita e do *Smart Object* do Photoshop —
um recurso **diferente** de "Ctrl+T + Enter", não uma variação da F39.

**Por que é uma frente grande.** O `Renderer` assume que o ladrilho `(tx, ty)` de uma camada é o
pixel `(tx, ty)` do canvas: `ResolveTileLayers` pega `layer->Grid().GetTile(tx, ty)` e entrega o
ponteiro direto em `TileRef` (`render/renderer.cpp:45-108`), com cache de projeção indexado por
`layer_revision`/`tile_revision` (`render/tile_projection_cache.hpp`). Uma matriz viva quebra essa
correspondência 1:1 e obriga a amostrar a origem por mapeamento inverso em **cada** ladrilho,
afetando o caminho quente, o cache e a região suja.

**Escopo por subsistema (conferido no código em 2026-12-12):**

- **Modelo de dados (`core/`)**: matriz afim 2×3 por camada, guardada na `Layer` (identidade
  `Layer::Id()`, I1) ou num mapa do documento; versão explícita para invalidar cache. Distorção/
  perspectiva (não afim) fica para uma segunda etapa — o gizmo atual já faz `quadToQuad`, mas um
  nó vivo não afim é bem mais caro.
- **Compositor (`render/`)**: `ResolveTileLayers`/`TileRef` passam a apontar para uma amostragem
  transformada; novo cache "ladrilho transformado" com chave `(layer_id, matriz, revisões)`;
  invalidação ao mexer no gizmo. Máscara de camada, clipping, opacidade e modo de mesclagem
  aplicados **depois** da amostragem, na mesma ordem de hoje (I6). Seleção de pixels precisa
  mascarar no espaço transformado. Determinismo bit-exato entre threads e plataformas
  (`tests/test_tile_composite.cpp`; GoldenReplay sem regenerar).
- **`.draw` (`io/draw_format.hpp`)**: `DrawLayerHeader` (v1) não tem matriz. Caminho limpo: um
  **apêndice opcional** `DRAW_TRANSFORM_1`, no mesmo padrão de `DRAW_LINEWORK_1`/`DRAW_WET_1`, que
  um leitor antigo ignora — o arquivo abre achatado, visualmente igual. Alternativa: subir
  `DRAW_VERSION`, com migração. Decidir entre apêndice (retrocompatível) e versão nova.
- **`.sai2` (`io/sai2_writer.cpp`)**: o formato não tem matriz. Ao salvar em `.sai2`, **aplicar**
  a transformação nos pixels (bake) ou recusar com aviso. Decisão explícita.
- **Coop (`net/coop_protocol.hpp`, v6)**: a matriz vira estado compartilhado; mensagens de
  "iniciar/atualizar/confirmar transformação em N camadas" com ids + matriz; os dois lados precisam
  compor os mesmos pixels (I8). Ou se replica a matriz e cada lado compõe, ou a autoridade aplica e
  transmite pixels (o que destrói o "não destrutivo"). A primeira é a única compatível com o
  recurso; custo de protocolo e sincronização.
- **Undo (`core/history_manager.hpp`)**: o passo guarda a matriz antiga/nova por camada (barato),
  não tiles; interage com o item composto da F39.
- **Miniaturas, exportação e leituras pontuais**: `ImageExporter::RenderToRgba`, miniaturas do
  painel, balde/referência (`ComposeTileStraight`) e conta-gotas precisam respeitar ou aplicar a
  matriz. O exportador compõe pelo `Renderer`, então herda a mudança; o resto é conferir caso a
  caso.
- **Linework**: nós vetoriais teriam a matriz aplicada na rasterização; decidir se a matriz fica no
  modelo vetorial ou se os nós são transformados.

**Sub-fases sugeridas (se um dia virar frente):**
- [ ] **C1 — Modelo e `.draw`.** Matriz afim por camada + apêndice `DRAW_TRANSFORM_1` +
  round-trip (I10); leitor antigo abre achatado.
- [ ] **C2 — Compositor afim.** Amostragem transformada por ladrilho, cache e invalidação;
  determinismo bit-exato. Gate: mesmo hash com 1 e N threads.
- [ ] **C3 — Ctrl+T vivo.** Gizmo edita a matriz sem reamostrar; aplicar/achatar explícito;
  seleção de pixels no espaço transformado.
- [ ] **C4 — Coop, `.sai2`, miniaturas e exportação.** Protocolo novo, bake no `.sai2`, telas
  coerentes; GoldenReplay sem regenerar.

**Gate de saída (quando/se for feito):**
- Mover/girar/escalar N camadas pelo gizmo **não** altera os bytes dos tiles até o "aplicar";
  aplicar e exportar produzem os mesmos pixels do caminho A da F39 (hash).
- `.draw` com matriz abre em build antigo como raster achatado idêntico; round-trip preserva a
  matriz no build novo.
- Coop: os dois lados terminam com os mesmos pixels; queda e retomada preservam a matriz.
- RAM dentro do teto do topo; cache não estoura; G1/G1c/G2/G3/G3b/G4 vazios, G5 vazio, G6 = 1,
  G7 sem crescimento.

**Riscos que justificam adiar:** mexe no caminho quente do compositor, no formato de arquivo, no
protocolo do coop e na exportação **ao mesmo tempo**, o que contraria a regra de uma frente por vez
com o código verde entre elas. A F39 (caminho A) entrega o pedido com muito menos superfície.

**Decisões em aberto da C:** afim primeiro ou afim + distorção; matriz por camada ou por grupo;
apêndice vs versão nova no `.draw`; bake ou recusa no `.sai2`; replicar matriz ou autoridade aplica
no coop.

---

## F40 — Biblioteca de pincéis, texturas, paletas e referências [EM ANDAMENTO — primeira versão entregue]

Pedido do usuário em 2026-12-11: "Pincéis, paletas, texturas, referências — a galera tem 400 brushes
e não acha nenhum. Quer biblioteca, tags, preview." Peso G. Só interface e armazenamento de
preferências: não muda pixels (I8), não entra no desfazer (I2) nem no coop. Amplia a F34 (mover para
outra sub-ferramenta, ícone, favorito e nome inteiro), que continua sendo o primeiro passo barato.

Objetivo: uma biblioteca única de recursos de pintura — pincéis, texturas, paletas e imagens de
referência — com busca, tags, favoritos e prévia, que continue rápida com centenas de itens.

**Primeira entrega (2026-12-12) — organizar por tópico e tag.**
Responde direto ao pedido "organizar por tag e separar por tópico, para os caras conseguirem criar
brushes, canetas, apagadores e afins", sem esperar o índice sob demanda.
- `BrushPreset` ganhou `tool_category` (sub-ferramenta: caneta, lápis, pincel, aerógrafo, borrão,
  borracha) e `tags` (até 16, 32 caracteres cada), gravados no `META` do `.drawbrush`. Ausentes no
  arquivo antigo = **Brush** sem tags, comportamento de antes.
- Os embutidos foram separados por tópico na paleta: Caneta Tinta → Caneta; Aerógrafo → Aerógrafo;
  Marcador → Lápis; Borrões/Desfoque → Borrão; Borracha → Borracha; o resto → Pincel.
- A paleta ganhou busca por nome/tag (sem maiúsculas nem acentos) e filtro por tag; criar pincel
  nasce no tópico aberto, importados continuam em Pincel.
- Editor de pincel ganhou **Sub-ferramenta** e **Tags** (separadas por vírgula). Selecionar um
  preset muda a paleta e a faixa para o tópico dele; a memória de categoria (B/P/E) guarda o preset
  no tópico certo. Preset de borracha não substitui o "último traço" do E.
- Só UI/preferências: nenhum pixel, undo ou coop mudou; GoldenReplay sem regenerar; G3 = 0,
  G4 vazio, G5 vazio, G6 = 1, G7 sem crescimento. Teste: `test_brush_organization` (93/93).
- O que falta da F40 continua nas sub-fases abaixo: índice/carga sob demanda (F40a), favoritos,
  ordenação e "recentes" (F40b), miniatura virtualizada (F40c), texturas/paletas nomeadas (F40d),
  referências (F40e) e pacote da biblioteca (F40f).

**Ponto de partida** (conferido no código em 2026-12-11):
- O `BrushManager` carrega todos os pincéis e decompõe todas as máscaras no construtor
  (`brush_manager.cpp:58-61` → `io/brush_store.cpp:225-249` → `io/brush_file.cpp:150-237`). 400
  pontas de 512 px podem passar de 100 MB só de máscara, sem contar quadros e textura.
- A paleta materializa um `QWidget` por pincel e gera o ícone de cada um com escala suave da ponta a
  cada `BuildToolGrid` (`ui/brush/brush_palette_widget.cpp:106-172`,
  `ui/brush/brush_preset_icon.cpp:48-85`). Qualquer criação, edição, duplicação, importação ou
  exclusão reconstrói a grade inteira.
- `BrushPreset::id` é estável (é ele que vai para `palette_order.json`); `category` é texto livre e
  não há campo de tags, favorito nem miniatura própria no preset.
- Textura mora dentro de cada `.drawbrush` (`params.texture`) ou como receita procedural; não há
  biblioteca compartilhada. A janela de referência (F29) abre uma imagem; a paleta (F30) guarda
  cores recentes e uma paleta de imagem (`DRAWPLT1`), não paletas nomeadas.
- A ordem da paleta (`palette_order.json`) é a única lista persistida; não há índice de busca nem
  miniaturas em disco.

**Sub-fases** (nesta ordem):
- [ ] **F40a — Índice leve e carga sob demanda.** Um índice por recurso (id, nome, tags,
  categoria/sub-ferramenta, miniatura, tamanho/hash da máscara, mtime) que abre sem descomprimir as
  máscaras; ponta, quadros e textura carregam quando o pincel é selecionado ou a prévia aparece. O
  `.drawbrush` continua sendo a fonte de verdade; gravação, `.bak` e `.corrupt` seguem a F21i. O
  hash da máscara permite guardar uma cópia só de ponta/textura idêntica repetida entre pincéis
  (limitação da F21i: a janela do zlib não deduplica). Medir abertura a frio e pico de RAM com 400
  pincéis antes/depois; o pincel selecionado tem de pintar bit a bit igual.
- [ ] **F40b — Tags, busca e favoritos.** Lista de tags e favorito no preset e no índice (campo novo
  no `META` do `.drawbrush`; ausente = comportamento de hoje). Barra de busca por nome/tag (sem
  diferenciar maiúsculas nem acentos), chips de tag, ordenação (nome, recente, favorito) e "usados
  recentemente". Persistir em `<config>/brushes/` (índice e preferências), nunca no `.draw`.
- [ ] **F40c — Prévia e grade escalável.** Miniatura própria (ponta e traço) gerada uma vez e
  guardada no índice; grade virtualizada ou paginada para não criar 400 widgets e 400 ícones de uma
  vez; atualizar só a célula alterada; painel de prévia do item selecionado (ponta, traço,
  parâmetros).
- [ ] **F40d — Texturas e paletas na mesma biblioteca.** Textura compartilhada com nome, tags,
  miniatura e id estável, referenciada pelo pincel (o `.drawbrush` pode embutir uma cópia se o id
  sumir, como hoje); paletas nomeadas (criar, renomear, importar, exportar, tags), mantendo as cores
  recentes da F30. O seletor de cor em si (formatos de roda) é a F43. Tudo em
  preferências/configuração; o documento não muda.
- [ ] **F40e — Referências.** Biblioteca de imagens de referência com nome, tags e miniatura, várias
  abertas ao mesmo tempo (o board é a F41a); arrastar da biblioteca para o board ou para o canvas.
  Decidir se guarda só o caminho ou uma cópia; no primeiro caso, caminho sumido mostra a miniatura e
  um aviso.
- [ ] **F40f — Importar/exportar a biblioteca.** O pacote `.drawbrushes` da F21i leva os pincéis;
  acrescentar (ou criar um pacote irmão) texturas e paletas com os mesmos tetos de bomba zip,
  entradas ruins puladas e as outras abrindo. Exportar "todos" ou "selecionados".

**Gate de saída:**
- 400 pincéis: abertura a frio, abrir a paleta e editar um pincel medidos antes/depois; máscara de
  pincel não selecionado não é descomprimida (RSS medido), dentro do teto de memória do topo.
- Busca, tag e favorito sobrevivem a reiniciar; `.drawbrush` e `palette_order.json` antigos abrem
  iguais; `BrushEditorEngine/BrushStore` e `BrushPack` sem regressão.
- Nenhum pixel, undo ou coop muda (I2, I8); GoldenReplay sem regenerar; G3 = 0, G4 vazio, G5 vazio,
  G6 = 1, G7 sem crescimento.
- Teste de UI por eventos de mouse, como os de hoje; duas larguras de painel.

**Decisões em aberto (responder antes da F40a):**
1. O índice fica num arquivo só (`palette_index.json`) ou dentro de cada `.drawbrush` como metadado
   leve? Proposta: arquivo só, regravado atômico, com o `.drawbrush` como fonte de verdade.
2. A carga sob demanda entra por uma fachada nova (`BrushLibrary`) ou muda o `BrushManager`?
   Proposta: fachada, para o motor e os testes atuais não sentirem.
3. Pacote da biblioteca: estender `.drawbrushes` ou criar um formato irmão? Proposta: irmão
   (`.drawassets`), mantendo `.drawbrushes` compatível.
4. Referência: caminho só, caminho + miniatura, ou cópia embutida? Proposta: caminho + miniatura
   agora; cópia depois, se o usuário pedir.

---

## F41 — Referência integrada: board, conta-gotas, guias e simetria [EM ANDAMENTO — perspectiva (F41c), régua reta (parte da F41d) e simetria local (F41e) entregues]

Pedido do usuário em 2026-12-11: "Referência integrada. Board de referências, conta-gotas de imagem,
grade de perspectiva, régua, simetria — sem sair do app." Peso M/G. Reaproveita a janela de
referência da F29 e absorve a entrega de F27 (simetria) e F31 (réguas de perspectiva), que passam a
ser as sub-fases daqui; não há duas implementações. Nada disso muda o documento: guias e board são
apresentação (I7). Simetria e encaixe mudam pixels e precisam ser determinísticos (I8).

**Ponto de partida** (conferido no código em 2026-12-11):
- `reference_window` (F29) abre **uma** `QImage`, com zoom, giro e conta-gotas
  (`SetPickMode`/`PickColorAt` emitem `colorPicked`); não há board, abas nem várias imagens.
- O conta-gotas do canvas (`canvas_pointer_handler.cpp`) e o da referência são caminhos separados;
  Alt no canvas pega do documento, nunca da referência.
- Não há guia, régua nem simetria em `tools/`; F27 e F31 estão só no roadmap.
- O traço é calculado antes do motor (`StrokePoint` + estabilizador); um encaixe de guia precisa
  acontecer nesse ponto, não dentro do carimbo (I8).
- O board pode reaproveitar a biblioteca de referências da F40e (id, tags, miniatura).

**Sub-fases** (nesta ordem):
- [ ] **F41a — Board de referências.** Várias imagens numa janela só (miniaturas/abas, arrastar
  para reordenar, fechar), cada uma com zoom e giro próprios; arrastar arquivo para dentro
  (pendência da F29) e escolher uma imagem para o conta-gotas. Layout do board nas preferências do
  usuário, nunca no `.draw`.
- [ ] **F41b — Conta-gotas de imagem integrado.** Um só atalho/modo pega cor da referência ativa (ou
  da imagem sob o cursor, no board) e do canvas; a origem aparece no cursor/selo. O `Alt` do canvas
  continua pegando do documento; o da referência não pinta nem cria histórico. Reaproveitar
  `reference_window::PickColorAt` e o mesmo sinal `colorPicked` das F29/F30.
- [x] **F41c — Grade de perspectiva (F31).** Guias de 1, 2 e 3 pontos desenhados sobre o canvas,
  com linhas de fuga e encaixe do traço antes do motor. Mostrar/ocultar sem recompor o documento;
  guardar por documento ou por preferência — decidir antes.
  - *Entregue (2026-12-12), a pedido do usuário, antes da F41a:* tipos "Perspectiva: 1, 2 e 3
    pontos" na ferramenta Régua. Cada traço fica numa reta que passa pelo ponto onde começou; a
    direção é a linha de fuga mais alinhada com o movimento, decidida depois de 6 px de tela e
    travada até o fim do traço. Um ponto: também horizontal e vertical. Dois: também a
    perpendicular ao horizonte. Os pontos de fuga nascem em posição de fábrica (por tipo) e se
    arrastam com a Régua; podem ficar fora da folha.
- [ ] **F41d — Régua.** Guias retos (qualquer ângulo, com encaixe por Shift), elipse/círculo e
  curva; o traço segue a guia como se fosse uma máscara, sem mudar o motor. Mesma regra de
  perspectiva: encaixe antes de `StrokePoint`.
  - *Entregue (2026-12-12): só a régua reta.* Ferramenta nova **Régua** (`ToolId::Ruler`,
    categoria `Guide`, botão próprio na faixa): arrastar desenha a régua, as alças ajustam, Shift
    prende o ângulo de 15 em 15 graus. Os traços de pincel correm **paralelos** à régua, a partir
    de onde começaram. Atalhos sem tecla de fábrica: `tool.ruler` e `paint.toggle_guide`.
  - *Acrescentado (2026-12-12), a pedido do usuário, sem mexer no que já existia:* tipo **Régua
    livre** (`GuideKind::RulerOnLine`): o traço corre **sobre** a régua, onde quer que comece (o
    primeiro ponto é levado para cima dela). Nas duas réguas, arrastar pelo corpo move a régua
    inteira sem mudar o ângulo. A "Régua reta" (traços paralelos) segue igual. Ainda é uma régua
    só por vez.
  - *Como foi feito (vale para F41c e F41d):* modelo puro em `tools/stroke_guide.*`
    (`StrokeGuide`, `GuideSnap`); canvas em `ui/canvas/canvas_guide_handler.*`. O encaixe é uma
    chamada em `CanvasStrokeHandler::ProcessStrokeInput`, antes do `StrokePoint`: motor, gravação
    de replay e coop recebem o ponto já encaixado, sem mudança de formato nem de protocolo. Guia
    desligada não toca o caminho do traço. Teste `GuideUi` (traço encaixado = traço reto feito à
    mão, por hash). CTest 97/97.
  - *Limites declarados:* a guia é da janela do canvas (I7): não é salva, não é por documento e
    não reinicia ao trocar de documento (decisão 1 abaixo segue aberta). Só traço de pincel
    encaixa; Linework, reta com Shift, balde e seleção não. O anel do cursor segue o ponteiro, não
    o ponto encaixado.
  - *Pendente:* elipse/círculo e curva. O estabilizador fica dentro do motor e puxa o traço em
    linha reta até o alvo, o que cortaria uma curva por dentro: a saída sem mexer no motor é gerar
    pontos densos ao longo do arco antes do `StrokePoint`, com o estabilizador desligado no traço.
    Falta também medir o custo do desenho das linhas de fuga durante o traço e testar no
    Windows/Wine e com mesa de verdade.
- [ ] **F41e — Simetria (F27).** Espelho vertical, horizontal e radial (N eixos) ao desenhar; um
  passo de desfazer por traço e mesmo resultado no replay e no coop (I8). Primeira versão só para
  traço de pincel (não para transformar, selecionar ou Linework) — declarar.
  - *Entregue (2026-12-12): simetria local.* Modos "Espelho esquerda ↔ direita", "Espelho cima ↔
    baixo", "Quatro cantos" e "Radial" (2 a 16 traços) na seção Propriedades [Régua]; o centro
    nasce no meio da folha e se arrasta com a Régua. Atalho `paint.toggle_symmetry`, sem tecla de
    fábrica. Um gesto = um passo de desfazer.
  - *Acrescentado (2026-12-12), a pedido do usuário, sem mexer nos modos de antes:* modo **Espelho
    livre** (`SymmetryMode::FreeLines`): de 1 a 8 linhas de espelho pelo centro, em qualquer
    ângulo. Com a Régua, um anel sobre a primeira linha gira todas (Shift: de 15 em 15 graus); o
    painel tem "Linhas" e "Ângulo". Uma linha em pé é exatamente o espelho esquerda ↔ direita;
    N linhas dão 2N traços (um espelho por linha mais os giros entre elas). Linha a múltiplo de
    45° usa coeficientes exatos.
  - *Como foi feito:* o motor guarda o estado de um traço só, então cada cópia tem um
    `BrushEngine` próprio (`ui/canvas/canvas_symmetry_handler.*`), alimentado com os pontos do
    original transformados (`tools/stroke_symmetry.*`), sempre na ordem original → cópias. O
    motor não foi alterado. O desfazer recebe os retratos dos ladrilhos nessa mesma ordem e
    `AdoptOldTiles` guarda o primeiro, que é o de antes do gesto. Funciona com todos os pincéis
    (Smudge, molhado, cerdas, Sketch), porque cada cópia tem o próprio estado. A régua e a
    perspectiva se combinam: o ponto é encaixado e depois copiado.
  - *Verificado:* teste `SymmetryUi` — cada modo exato (os dois espelhos, quatro cantos, radial de
    4) deixa os mesmos pixels dos traços feitos um a um à mão nos pontos transformados (hash);
    desfazer e refazer num passo; centro arrastado; régua + espelho. CTest 98/98.
  - *Medição (2026-12-12, Debug `-O3`, offscreen, caneta de 10 px, traço de 61 pontos e 346
    carimbos, melhor de 5):* 1 traço 2,07 ms · 2 traços 2,81 ms · 8 traços 7,68 ms · 16 traços
    13,64 ms. Cresce quase em linha reta, perto de 0,75 ms por cópia neste traço. Pincel grande
    não foi medido.
  - *Limites declarados:* (1) ~~em sala do Draw Coop a simetria não vale~~ — resolvido em
    2026-12-17, ver F41f; (2) **a gravação de replay
    guarda só o traço original** — o replay precisa saber que o traço era simétrico, também F41f;
    por isso a caixa segue aberta; (3) com cópias não há forma automática (F26) nem a reta com
    Shift é copiada; (4) a ponta do pincel é girada, não espelhada como imagem: ponta assimétrica
    não sai refletida de verdade; (5) variação de cor por traço e espalhamento são sorteados por
    cópia (a semente vem do primeiro ponto), então não saem idênticos entre as cópias; (6) o centro
    volta ao meio da folha ao trocar de documento e não é salvo.
- [ ] **F41f — Coop e persistência.** Simetria e encaixe viajam como parâmetros do traço (versão
  nova do fio se o formato mudar); guias/board são locais (não entram no `.draw`). Nos dois lados o
  traço termina com os mesmos pixels.
  - *Entregue (2026-12-17), a pedido do usuário: simetria na sala do Draw Coop.* O encaixe na guia
    já ia para a sala (o ponto é encaixado antes do `StrokePoint`). A caixa segue aberta pela
    persistência: a gravação de replay ainda guarda só o traço original.
  - *Como foi feito:* a cópia do traço virou tipo do motor (`brush/stroke_copy.*`: a transformação,
    o ponto e os parâmetros do pincel vistos pela cópia); `tools/stroke_symmetry.*` continua dono
    dos modos e usa esse tipo. `STROKE_BEGIN` leva o centro e as cópias (**protocolo 9**; todos na
    sala precisam da mesma versão do programa). O anfitrião (`CoopAuthority`) tem um motor por
    cópia e entrega cada ponto ao original e depois a cada cópia, a mesma ordem da tela; guarda o
    primeiro retrato de cada ladrilho, colhido nessa ordem, e fecha o gesto num commit só. Na tela,
    com cópias numa sala, o que a sala acompanha durante o traço e recebe no fim são os retratos do
    gesto inteiro (`CanvasSymmetryHandler::RoomOldTiles`), não só os do motor do original. A prévia
    de quem assiste (`CoopStrokeOverlay`) desenha a linha do original e a de cada cópia.
  - *Verificado:* `CoopSymmetry` (conjunto `CoopLoopback`, anfitrião e convidado de verdade):
    radial de 6 com as cópias se cruzando sobre tinta que já estava lá — os dois lados iguais ao
    gesto feito sem rede; um desfazer na sala devolve o documento de antes e refazer volta; gesto do
    anfitrião chega ao convidado; segundo gesto antes da confirmação do primeiro; com o Dedo (que
    muda com a ordem das cópias) a sala dá o resultado da ordem de quem pintou; mensagem com mais
    de 15 cópias, coeficiente maior que 1 ou centro inválido é recusada. `SymmetryUi` caso 7: na
    janela real, os ganchos da sala alimentam um `CoopAuthority` sobre um documento gêmeo, e os
    dois terminam com os mesmos pixels com estabilizador S-5 (tiques de catch-up), na reta com
    Shift e com a simetria desligada. CTest 53/53 (139 testes).
  - *Limites declarados:* (1) custo: o anfitrião passa a pintar todas as cópias do traço de um
    convidado (até 16 traços por gesto); o tempo no anfitrião não foi medido, vale a medição por
    cópia da F41e; (2) o seno e o cosseno do azimute da caneta inclinada são calculados nos dois
    lados: entre Linux e Windows podem diferir no último bit, e aí o resultado oficial do
    anfitrião substitui a prévia ao soltar (não testado no Wine); (3) duas janelas de verdade numa
    sala e caneta de verdade não foram testadas; (4) pintar na máscara segue fora da sala, com ou
    sem simetria.

- [ ] **F41g — Várias réguas e linhas de simetria independentes** (registrada em 2026-12-12).
  Hoje há uma régua por vez (`StrokeGuide` guarda um par de pontos) e as linhas do espelho livre
  passam todas pelo mesmo centro, igualmente espaçadas (`SymmetrySettings`). Entrega: uma lista de
  réguas, cada uma com lugar e ângulo próprios (o traço encaixa na mais próxima de onde começa), e
  linhas de espelho soltas, cada uma com centro e ângulo próprios. Gate: com uma régua e uma linha
  o resultado é o de hoje (hash); apagar e reordenar não toca o documento nem o histórico; o custo
  por cópia segue a medição da F41e. Decidir antes: como duas linhas de espelho soltas se combinam
  (cada uma copia só o original, ou as cópias se copiam entre si).

**Gate de saída:**
- Guia desligada = pixels de hoje, bit a bit (GoldenReplay sem regenerar); board e guias não mudam
  pixels, undo nem arquivo (I7).
- Simetria/encaixe ligados: mesmo evento = mesmos pixels no Linux e no Wine; um traço = um item de
  desfazer (I2/I3); nos dois lados do coop o canvas termina igual (I8).
- Board e conta-gotas sobrevivem a reiniciar; arquivo de referência sumido não trava o app.
- G3 = 0, G4 vazio, G5 vazio, G6 = 1, G7 sem crescimento; memória dentro do teto do topo.

**Decisões em aberto (responder antes da F41a):**
1. Guias por documento (view) ou preferência global? Proposta: por documento, no perfil de layout,
   sem entrar no `.draw`.
2. Simetria vale para seleção, transformação, balde e Linework? Proposta: só traço de pincel na
   primeira versão.
3. Régua curva: spline livre ou arcos/elipses apenas? Proposta: reta + elipse na primeira versão.
4. O board é janela flutuante, dock ou aba do documento? Proposta: janela própria, sempre no topo
   como a F29, com o layout guardado.

---

## F42 — Exportação sem drama [EM ANDAMENTO — F42a e F42b entregues em 2026-12-16]

Pedido do usuário em 2026-12-11: "Exportação sem drama. PSD, PNG com transparência, PDF, SVG, e
'exportar camada por camada' que funcione." Peso G. Não muda o documento, o undo nem o coop: é só
leitura (snapshot quando preciso). PSD aproveita a F24; esta fase cuida do fluxo e dos formatos que
faltam.

**Ponto de partida** (conferido no código em 2026-12-11):
- `ImageExporter::RenderToRgba(canvas, flatten_paper)` já sabe compor sem o papel
  (`flatten_paper=false`), e o codificador cobre PNG/JPEG/BMP/WebP (`io/raster_image_codec`,
  `ui/qt_bridge/qt_raster_codec`); a UI sempre chama com `true` e o filtro só oferece PNG, JPEG e BMP
  (`ui/document/document_controller.cpp:279-296`). Ou seja, PNG com transparência existe no motor,
  falta expor.
- Não há PDF, SVG nem exportação por camada; o `Renderer` compõe o documento inteiro
  (`Renderer::CompositeRect`, I6).
- PSD hoje é só a F24 (abrir e salvar); não há escritor de exportação separado.
- O autosave já usa snapshot em worker (F8); exportar de um documento em edição precisa da mesma
  ideia para não pegar um estado pela metade.

**Sub-fases** (nesta ordem):
- [x] **F42a — PNG com transparência de verdade (2026-12-16).** Diálogo "Exportar Imagem"
  (`ui/dialogs/export_dialog`, fluxo em `ui/document/document_export.cpp`) com formato (PNG/JPEG/BMP)
  e "Fundo transparente" (só PNG), lembrando a última escolha (`settings.bin`, apêndice `DRAWEXP1`
  depois do da curva de pressão, `io/user_settings_export_io`). **Correção achada no caminho:** o
  "papel" nunca entrava na exportação: o compositor grava a imagem por cima da superfície
  (memcpy em `WriteTileSurfaceRegion`) e apagava o papel pintado antes, então o PNG saía sempre
  transparente onde não havia tinta, mesmo com papel branco. Agora o papel entra **depois**, por
  baixo (`PutPaperUnder` em `io/image_exporter.cpp`). Por isso o gate "papel ligado = pixels de
  hoje" não vale: hoje era o papel ausente. GoldenReplay e o golden do Linework **não foram
  regenerados**: foram gravados sem papel e agora pedem "sem papel" explicitamente (mesmos bytes).
  Ficou para a F42f: prévia com xadrez e escala/DPI.
- [x] **F42b — Exportar camada por camada (2026-12-16).** Decisões do usuário: escolher no diálogo
  (visíveis por padrão, todas ou selecionadas no painel; pasta selecionada leva o que tem dentro),
  pasta vira **prefixo** no nome ("Pasta - Camada"), cada arquivo **como aparece** (opacidade da
  camada × pastas acima e máscara aplicadas, em Normal), e liberado na sala do coop. Motor em
  `io/layer_export` (sem Qt): `PlanLayerExport` (nomes limpos para o sistema de arquivos; repetido
  ganha `_<id>`), `RenderLayerToRgba` (a camada num canvas à parte, dividindo ladrilhos) e
  `ExportLayersToFolder` (erro por arquivo sem parar os outros). Modo de mesclagem e recorte não
  saem (declarado no tooltip e na ficha 05). Gate: a pilha dos arquivos recompõe a imagem sem papel
  com diferença ≤ 2 por canal (a opacidade aplicada antes, no arquivo, arredonda diferente de
  aplicá-la na mistura; por isso não é hash exato) e o documento não muda (hash). Teste `ExportUi`.
- [ ] **F42c — PDF.** PDF raster (uma página por documento, ou uma por camada/página escolhida), com
  tamanho de página, margem e compressão Flate; escritor em C++ puro em `io/` (sem Qt, G3 = 0), com
  o documento lido por snapshot. Gate: abre em dois leitores, página e pixels conferidos; sem
  dependência nova no build Windows.
- [ ] **F42d — SVG.** Camadas Linework saem como `<path>` vetorial; camadas raster entram como
  `<image>` embutida (base64 PNG) ou ficam de fora, à escolha. Declarar que modos de mesclagem e
  texturas podem não bater em todos os visualizadores. Gate: abre no navegador e no Inkscape; traço
  vetorial comparado com o raster do app dentro da tolerância acordada.
- [ ] **F42e — PSD.** Usa o escritor da F24 (desbloqueada: o gravador existe e hoje sai pelo
  "Salvar como", com o aviso do que se perde). Falta entrar no diálogo único da F42f. Sem segundo
  caminho de escrita.
- [ ] **F42f — Um diálogo só.** Formato, escala/DPI, transparência, camada por arquivo, destino e
  padrão de nome num diálogo; progresso e cancelar; erro por arquivo sem parar os outros. Exportar
  de um snapshot em worker quando o documento estiver em edição/coop.

**Gate de saída:**
- PNG transparente e por camada conferidos por hash; PDF/SVG abrem fora do app; PSD segue o gate da
  F24.
- Nada do documento muda: undo, `.draw`/`.sai2` e coop intactos; GoldenReplay sem regenerar.
- Memória: canvas grande medido antes/depois, respeitando o teto do topo (1 GB livre); exportação
  cancelada libera o buffer.
- G3 = 0, G4 vazio, G5 vazio, G6 = 1, G7 sem crescimento; Windows/Wine com o mesmo resultado.

**Decisões** (1 e 4 respondidas em 2026-12-16: escolher no diálogo, prefixo, como aparece; coop
liberado):
1. Camada por camada: visíveis (proposta), todas, ou selecionadas? Grupos: pasta real ou prefixo?
2. PDF raster (proposta) ou vetorial para Linework?
3. SVG: camadas raster embutidas (proposta) ou só Linework vetorial?
4. Exportar durante o coop: liberado com snapshot (proposta) ou bloqueado como recortar/colar?

---

## F43 — Seletor de cor: roda, quadrado, triângulo e elipse [EM ANDAMENTO — formatos entregues; falta a F43e]

Pedido do usuário em 2026-12-12: "a roda de cor para poder variar entre os formatos conhecidos né,
quadrado e triângulo e aquela elipse cromático." Peso M. Só interface: não muda pixels (I8), não
entra no desfazer (I2) nem no coop; a cor que sai é a mesma que o pincel já usa. Independe da F40; a
F40d só acrescenta as paletas nomeadas ao lado do seletor.

Objetivo: trocar de formato sem perder a cor — anel+quadrado (o de hoje), quadrado SV, triângulo
HSV e elipse cromática — com o mesmo modelo HSV, o mesmo Hex e os mesmos sinais.

**Ponto de partida** (conferido no código em 2026-12-12):
- `ColorWheelWidget` (`ui/color/color_wheel_widget.*`) desenha **um** formato, o clássico SAI: anel
  de matiz + quadrado SV interno (`PaintHueRing`, `PaintSvSquare`, `GetSvBounds`), com cache do
  quadrado por matiz (`RegenerateSvCache`) e arraste separado (`ColorWheelDragTarget::HueRing` /
  `SvSquare`). Não há controle de formato.
- O modelo é HSV (`hue_`/`sat_`/`val_`), com Hex no topo; `ColorSlidersWidget` tem abas RGB e HSV.
  Não há HSL/CMYK nem triângulo.
- `ColorWheel` (`ui/color/color_wheel.cpp/.hpp`, "RenderImGui") não está no CMake e não tem
  chamador: é código morto, não o caminho vivo. Remover é classe 4 (só com pedido).
- O estilo vem do tema (`ThemeProject::WorkspaceWidgetsTheme::ColorWheelHexInputStyle` etc.);
  formato novo não pode usar cor nem tamanho solto.
- Cor primária/secundária e transparência já persistem no `LayoutSnapshot`
  (`ui/workspace/window_layout_persistence.cpp:198-201, 292-293`). O **formato** é preferência de
  interface: apêndice novo no `settings.bin` (como F30/F37), sem mexer no layout nem no `.draw`.

**Sub-fases** (nesta ordem):
- [x] **F43a — Formato plugável e preferência.** Enum de formato (Anel+Quadrado = atual, Quadrado
  SV, Triângulo, Elipse), guardado no `settings.bin`; trocar de formato conserva a cor (converte de
  HSV, não emite `colorChanged` falso) e redesenha.
- [x] **F43b — Quadrado SV.** Grade saturação × valor com a matiz atual (anel ou slider);
  reaproveita o cache e o arraste de hoje. Sem perda de nitidez em painel pequeno.
- [x] **F43c — Triângulo.** Matiz no anel e saturação/valor no triângulo (decidir HSV × RGB);
  hit-test e clamp na borda, indicador e teclado.
- [x] **F43d — Elipse cromática.** Elipse de matiz com saturação radial e valor em controle
  separado (slider/quadrado), como nos pickers clássicos; anti-aliasing e indicador.
- [ ] **F43e — Integração e acessibilidade (parcial: cor pelo teclado entregue em 2026-12-13).** Teclado (setas/Home/End), dica de cor e lupa opcional;
  funciona com caneta; o mesmo `colorChanged`/Hex para todos os formatos; "trocar formato" também
  no menu de contexto do widget.

**Gate de saída:**
- A mesma cor (mesmo hex) escolhida em qualquer formato produz o mesmo `Color32` e o mesmo
  `colorChanged`; trocar de formato não altera a cor ativa nem o pincel.
- Sem regressão de pixels, undo ou coop; GoldenReplay sem regenerar.
- Teste de UI por eventos de mouse/teclado em duas larguras de painel; nenhum número/cor solto fora
  do tema; G7 sem crescimento.
- Preferência de formato sobrevive a reiniciar; `LayoutSnapshot` continua v1 (sem campo novo).

**Entregue em 2026-12-13 (F43a–F43d), a pedido do usuário** ("formato triangular", "esfera
cromática", "quadrado de cores padrão" e "sliders debaixo da roda"):
- Enum `ColorWheelShape` e apêndice `DRAWCLR1` no fim do `settings.bin`
  (`io/user_settings_color_io.*`); `LayoutSnapshot` continua v1.
- Geometria sem estado em `ui/color/color_wheel_geometry.*` (layout por formato, ida e volta
  posição ↔ matiz/saturação/valor); pintura em `color_wheel_paint.cpp`; menu, botão ▾ e arraste
  em `color_wheel_shapes.cpp`. O menu também abre com o botão direito.
- Os sliders RGB/HSV saíram da aba própria e ficam debaixo da roda, na aba **Roda**
  (`forms/startmain.ui`). O painel passou a ter três abas: Roda, Navegador e Recentes.
- Teste `ColorWheelShapes`: mesma cor em todos os formatos, em duas larguras de painel; trocar de
  formato não emite `colorChanged`; arraste preso na borda; preferência entre aberturas; sliders
  na mesma aba. CTest 101/101; G7 da `ui` caiu de 1175 para 1141.

**Decisões tomadas na entrega (trocar é barato, estão isoladas na geometria):**
1. Triângulo em HSV, com orientação fixa (não gira com a matiz): o alvo não foge da caneta.
2. Esfera inteira (matiz no ângulo, saturação no raio) com barra de valor ao lado, em vez de
   elipse de matiz + quadrado: é o que o usuário descreveu como "esfera cromática".
3. Quadrado com barra de matiz ao lado, para não depender de qual aba dos sliders está aberta.
4. O `ColorWheel` antigo (`color_wheel.cpp/.hpp`) ficou como estava (remover é classe 4).

**Limites declarados:**
- O índice da aba aberta do painel é guardado no layout (v1). Como a aba Sliders deixou de
  existir, um layout ou perfil salvo antes pode abrir o painel numa aba vizinha na primeira vez.
- **F43e em parte (2026-12-13):** a cor pelo teclado entrou como seis ações de atalho editáveis
  (`paint.color_hue_up/down`, `..._saturation_...`, `..._value_...`, passo de 5° ou 5%, sem tecla
  de fábrica; `ColorWheelWidget::StepColor`), em vez de setas/Home/End com foco na roda: dar foco
  de teclado à roda tiraria do canvas as teclas seguradas (Shift da reta, Alt do conta-gotas)
  depois de cada escolha de cor. Faltam a dica de cor e a lupa.

---

## F44 — Redimensionar o canvas atual [EM ANDAMENTO — primeira versão entregue]

Pedido do usuário em 2026-12-12: "redimensionar um novo tamanho de canvas para não precisar criar
um novo e sim mudar a resolução do atual". Peso M/G. Muda dimensões do documento e pixels visíveis:
entra no desfazer (I2) e, no coop, precisa de mensagem própria (I8); não é um recurso só de
interface como F34/F40/F43.

Objetivo: mudar largura/altura (e, se decidido, o DPI) do documento aberto, preservando camadas,
pastas, máscaras, Linework, tinta molhada e seleção, num passo de desfazer, sem abrir documento
novo. A primeira versão é **tamanho do canvas** (não reamostra o desenho): crescer revela área nova,
diminuir descarta o que fica fora.

**Ponto de partida** (conferido no código em 2026-12-12):
- `Canvas::Resize` (`core/canvas.cpp:44-51`) só troca `width_`/`height_` (clamp 1..100000); não
  toca camadas, máscaras, umidade, Linework nem seleção, e **não tem chamador na UI**. Só é usado
  pelo replay (`brush/stroke_session.cpp:152`) e pelo desfazer do recorte
  (`core/history_operations.cpp:143`); `.agentes/agentes/02-transacao-undo.md:66` já registrava a
  ausência de chamador.
- A única mudança de dimensão que o usuário alcança hoje é o recorte: `Canvas::Crop`
  (`core/canvas.cpp:53-77`), `CanvasSelectionHandler::CropCanvas`
  (`ui/canvas/canvas_selection_handler.cpp:230-282`), snapshot em `CropCanvasData`
  (`core/history_manager.hpp:51-89`) e `HistoryManager::RecordCrop` (`core/history_manager.cpp:205`).
  O resize deve reusar esse desenho de snapshot, não inventar outro caminho de undo.
- `SparseGrid` é esparso e sem limite (`core/sparse_grid.hpp`): crescer é só mudar as dimensões; os
  ladrilhos antigos continuam nas coordenadas. Diminuir **não** descarta sozinho o que ficou fora, e
  o `.draw` grava todos os ladrilhos ativos (`io/draw_io.cpp:30-40, 113`) — sem poda, o conteúdo
  oculto viajaria no arquivo e reapareceria se o canvas crescesse de novo.
- O grid de Linework é derivado do modelo: `Canvas::Crop` traduz os nós e re-rasteriza
  (`core/canvas.cpp:61-67`). No resize, crescer precisa re-rasterizar para revelar o que antes era
  cortado; a seleção de pixels é limpa no Crop (`canvas.cpp:75`) e aqui precisa de regra própria.
- O DPI é escolhido na criação (`NewCanvasDialog::CanvasDpi`, `ui/dialogs/new_canvas_dialog.cpp:103-105`)
  e gravado no cabeçalho (`io/draw_io.cpp:179`), mas `Canvas` não tem `SetDPI`
  (`core/canvas.hpp:20-23`). Decidir se "resolução" inclui DPI.
- Não há ação de menu nem diálogo: `startmain.ui` tem Novo/Abrir/Salvar/Exportar e
  Seleção → Recortar (`actionRecortarSelecao`); não existe menu Imagem nem "tamanho do canvas".
  O `NewCanvasDialog` (tamanho, DPI, presets `kPresets`, trocar largura/altura) serve de base.
- Coop: a sala nasce com as dimensões do documento do host (`net/coop_host_c4.cpp:271-272`,
  `net/coop_authority_c4.cpp:108-109`), sem mensagem para mudá-las; redimensionar durante a sessão
  exige mensagem própria ou fica bloqueado na primeira versão.

**Entregue em 2026-12-12 (primeira versão):** motor em `core/canvas_resize.cpp`
(`Canvas::ResizeCanvas`, `Canvas::SetDPI`, `CanvasAnchor`), `CropGridToCanvas` público, snapshot
em `CropCanvasData` (DPI, máscaras) com `CaptureCanvasSizeSnapshot`/`ApplyCanvasSizeSnapshot` e
`HistoryManager::RecordCanvasResize`, comando em `ui/canvas/canvas_resize_handler.cpp`, fluxo em
`ui/document/document_resize.cpp` e ação **Imagem → Tamanho do Canvas...** (diálogo `NewCanvasDialog`
reusado; DPI editável; aviso ao diminuir; coop bloqueado). Testes: `test_suite_engine CanvasResize`
(14 casos) e `test_suite_ui UiInteractions` (diálogo + comando). Suíte 91/91, gates G1/G1c/G2/G3/
G3b/G4 vazios, G5 vazio, G6 = 1, G7 sem crescimento. **Falta:** prévia do retângulo novo e proporção
travada no diálogo (F44c), mensagem de coop para redimensionar em sessão (F44d) e verificação no
Wine. **Limite declarado da Linework:** o modelo vetorial preserva nós fora do canvas; o grid é
re-rasterizado e recortado, mas crescer de novo pode revelar traços que estavam fora (não é pixel
oculto do raster, que é descartado em definitivo).

**Sub-fases** (nesta ordem):
- [x] **F44a — Motor (sem Qt).** Operação única em `core/` que recebe largura, altura, âncora e
  incremento do DPI, e devolve `Status` (substitui o `noexcept` silencioso de `Canvas::Resize`):
  - crescer: mantém as coordenadas do conteúdo, desloca pela âncora e deixa a área nova
    transparente (o papel continua papel), re-rasterizando Linework;
  - diminuir: recorta os pixels fora dos novos limites no grid, na máscara e no plano de umidade
    (ladrilho parcial também perde a parte de fora), re-rasteriza Linework e ajusta a seleção;
  - âncoras: canto superior esquerdo e centro na primeira versão (ver decisão 2);
  - sem reamostragem: um pixel do desenho antigo continua com o mesmo valor.
- [x] **F44b — Desfazer/refazer num passo.** Snapshot em `CropCanvasData` estendido (dimensões,
  DPI, grids, máscara, umidade e Linework antes/depois); `HistoryManager::RecordCanvasResize` e
  `Bytes()` contando os tiles dos dois lados. A **seleção** acompanha o conteúdo mas continua fora
  do histórico (decisão da F1), então o undo devolve pixels e dimensões, não a seleção.
- [ ] **F44c — Diálogo e menu (parcial).** Ação "Imagem → Tamanho do canvas..." com largura, altura,
  DPI, trocar dimensões, presets do `NewCanvasDialog`, âncora e aviso ao diminuir; aplica por
  `DocumentController` e recomponhe a vista com `canvasCropped`/`strokeFinished`. **Falta** a prévia
  do retângulo novo sobre o documento e a proporção travada.
- [x] **F44d — Coop e arquivo.** `.draw` e `.sai2` já guardam largura, altura e DPI: nenhum campo
  novo no formato (I10), só o cabeçalho com os valores novos. No coop, a primeira versão fica
  **desabilitada** (como a F22d) até existir mensagem com as novas dimensões e a réplica recusar
  ladrilhos fora dos limites; decidir antes da F44a.

**Gate de saída:**
- Crescer e voltar ao tamanho original devolve o **mesmo documento**, bit a bit (hash ladrilho a
  ladrilho, `tests/canvas_pixel_hash.hpp`); encolher não deixa pixel oculto reaparecer.
- Um redimensionamento = **um** item de desfazer; `Bytes()` medido; pico de RAM dentro do teto do
  topo deste arquivo.
- Camadas, pastas, modos de mesclagem, opacidade, máscaras, Linework, umidade e seleção preservados
  nos limites declarados (I1, I2, I10); nenhum `GetTile`/`GetPixel` novo dentro de laço de pixel
  (G1/G1c).
- Round-trip `.draw` com as dimensões novas; comportamento do `.sai2` declarado.
- Mesmo resultado no Linux e no Wine; GoldenReplay sem regenerar (traços existentes não mudam);
  G1/G1c/G2/G3/G3b/G4 vazios, G5 vazio, G6 = 1, G7 sem crescimento.

**Decisões tomadas em 2026-12-12 (primeira versão):**
1. "Redimensionar" é só **tamanho do canvas** — cresce/diminui sem reamostrar o desenho. Escala de
   imagem fica para uma F44e futura, se pedida.
2. Âncoras: canto superior esquerdo e centro. Grade de 9 posições fica para depois.
3. Encolher descarta em definitivo o que fica fora, com aviso no diálogo. Não fica pixel oculto no
   arquivo (o raster é recortado no pixel, não só o ladrilho inteiro).
4. O DPI muda junto, sem efeito nos pixels; o valor não é reamostrado nem afeta o desenho.
5. Coop: redimensionar fica **bloqueado** na primeira versão, com mensagem ao usuário.
6. Seleção de pixels: acompanha o deslocamento e é recortada aos novos limites; continua fora do
   undo, como o `Crop` já faz hoje.

---

## F45 — Ignorar interações do Windows Ink [EM ANDAMENTO — falta o teste no Windows]

Pedido do usuário em 2026-12-12: "verificar a possibilidade de ignorar as interações do windows ink
ou algo do genero". Peso P/M (investigação; pode terminar em mitigação parcial ou em "não dá"). Não
muda pixels: filtra a entrada antes do traço.

Objetivo: com caneta no Windows, desenhar sem que os gestos do Windows Ink (toque de dedo ou palma,
pressionar e segurar, flicks) virem traço, clique ou navegação, mantendo pressão, inclinação e
azimute da caneta como hoje.

**Ponto de partida** (conferido no código em 2026-12-12):
- A caneta chega por `CanvasWidget::tabletEvent` → `CanvasPointerHandler::HandleTabletEvent`
  (`ui/canvas/canvas_widget.cpp:204`, `canvas_pointer_handler.cpp:214-246`), que monta o
  `CanvasPointerEvent` com pressão, inclinação e azimute. Mouse e toque caem em
  `mousePressEvent`/`mouseMoveEvent`.
- Não há `Q_OS_WIN` na entrada do canvas nem filtro por tipo de ponteiro: qualquer pressão primária
  inicia traço. O Qt liga por padrão `AA_SynthesizeMouseForUnhandledTouchEvents` e
  `AA_SynthesizeMouseForUnhandledTabletEvents`, então um toque de palma pode virar clique.
- `selection_launcher_widget` e `canvas_snapshot_view` também tratam `QTabletEvent`; o filtro, se
  houver, precisa valer para os três.

**Investigação (nesta ordem):**
- [x] **F45a — Medir o que chega.** Log temporário com tipo de evento, `pointingDevice()`
  (Mouse/Pen/TouchScreen/Eraser), botão, pressão e origem, numa mesa Windows com caneta e toque.
  Sem isso, otimizar é chute.
  *Entregue (2026-12-12):* `InputDiagnostics` (`ui/canvas/canvas_input_filter.cpp`), ligado só com
  `DRAW_INPUT_LOG=1`; vai para Aplicativo → Ver Logs, tag `Entrada`, movimentos só quando a origem
  muda. **Falta a medição na mesa Windows do usuário.**
- [ ] **F45b — Ignorar toque e mouse sintetizado.** Desligar a síntese de mouse a partir de toque
  (atributo de aplicação, definido antes do `QApplication`) e ignorar `TouchScreen` no canvas,
  mantendo `Pen` e `Mouse` reais. Testar se a palma ainda pinta e se o toque de um dedo some.
  *Feito (2026-12-12), sem desligar a síntese na aplicação inteira* (os painéis continuam
  respondendo ao dedo em tela de toque): o `CanvasWidget::event` aceita e descarta `Touch*` (o Qt só
  converte em mouse o toque recusado) e `ShouldIgnoreMouse` descarta, no canvas, no lançador de
  seleção e na vista de snapshot, o mouse vindo de `TouchScreen` e, depois do primeiro evento de
  tablet, o mouse vindo da caneta (cópia). Touchpad de notebook continua sendo mouse. Teste
  `InputFilter`.
- [ ] **F45c — Gestos do Windows Ink.** Se "pressionar e segurar" ou os flicks continuarem
  aparecendo, avaliar desativar o feedback da janela (API do Windows, ex.:
  `SetWindowFeedbackSetting`, atrás de `#if defined(_WIN32)` em `ui/`) ou capturar o evento antes do
  Qt. Registrar o que for possível; se só der para mitigar, declarar a limitação.
  *Implementado (2026-12-12), aguardando teste no Windows:* `DisableWindowsInkFeedback`
  (`ui/common/windows_ink_feedback.cpp`, só `_WIN32`) chama `SetWindowFeedbackSetting` (carregada
  em tempo de execução; Windows 8+) desligando os 11 retornos de toque/caneta e grava
  `MicrosoftTabletPenServiceProperty` (sem pressionar-e-segurar, sem retorno de toque/botão
  lateral, sem flicks) na janela do canvas a cada exibição (vale também para o canvas flutuante).
  Próximo passo se ainda incomodar: opção de API da mesa (Windows Ink × Wintab, `nowmpointer`).
  *Regressão corrigida (2026-12-12, relato do usuário):* com Windows Ink a bolinha do pincel não
  seguia a caneta pairando: o Ink entrega o hover como mouse da caneta e `ShouldIgnoreMouse`
  descartava também o movimento sem botão. Agora só clique/arrasto copiados são descartados.
  Relato junto: o cursor demora a aparecer ao levar a caneta (sem clicar) para outra parte da
  interface; causa ainda não confirmada. Para comparar na mesa: `DRAW_INK_FEEDBACK=1` pula
  `DisableWindowsInkFeedback`.

**Gate de saída:**
- Caneta: o mesmo traço de hoje (mesmos pixels, mesma pressão/inclinação; GoldenReplay sem
  regenerar).
- Dedo ou palma encostando na tela não pinta, não navega e não abre menu; o botão da caneta continua
  funcionando.
- Linux/Wine sem mudança de comportamento; nenhum `<Q*>` novo no motor (G3 = 0).
- Teste feito na máquina Windows do usuário (o Wine não reproduz o Windows Ink).

---

## F46 — Abrir documentos `.kra` do Krita [ENTREGUE em 2026-12-15 — falta o teste do gate]

Pedido do usuário em 2026-12-12: "conseguir abrir o .kra do krita". Peso G. Diferente da importação
de pincéis do Krita (`.bundle`/`.kpp`, já entregue): aqui é o **documento** — camadas, pastas,
nomes, visibilidade, opacidade e modos de mesclagem. Somente leitura; salvar `.kra` fica fora
(exportação continua na F42).

**Ponto de partida** (conferido no código em 2026-12-12):
- `.kra` é um zip com `mimetype`, `maindoc.xml`, PNGs por camada em `layers/` (grupos aninhados e
  máscaras) e `mergedimage.png`. O `ZipArchive` (`io/zip_reader.hpp`) já lê stored/deflate com
  CRC-32, teto de 10.000 entradas e 64 MB por entrada; hoje só o `.bundle` de pincéis o usa
  (`ui/brush/bundle_brush_import.cpp`).
- `FileManager::OpenDocument` reconhece `DRAW_CANVAS`, SAI 1 (`II`), SAI 2 (`SAI-`) e imagem
  raster; `.kra` cai em "não reconhecido" (`io/file_manager.cpp:36-100`). O filtro do diálogo lista
  `*.draw *.sai *.sai2` e imagens (`ui/document/document_controller.cpp:60-66`).
- O projeto não tem parser XML. `maindoc.xml` pode ser lido com `QXmlStreamReader` na camada de UI
  (sem Qt no motor, G3) ou com um leitor mínimo em `io/` — decisão em aberto.
- Os PNGs das camadas estão **dentro** do zip; `DecodeRasterImageFile` só lê caminho
  (`io/raster_image_codec.hpp`). Opções: decodificar em memória (novo decodificador) ou extrair
  para pasta temporária e reusar o decodificador atual. O `QImageReader` já decodifica PNG de
  buffer em `ui/brush/kpp_brush_import.cpp:182`.
- `Canvas` nasce com o DPI do XML; camadas usam `LayerType::Folder` + `ParentFolderId`,
  `SetOpacity` e `BlendMode` (`core/layer.hpp`, `core/blend_modes.hpp`).

**Sub-fases (nesta ordem):**
- [x] **F46a — Estrutura e camadas raster.** Validar zip e mimetype, ler `maindoc.xml`, criar o
  `Canvas` com largura/altura/DPI e uma camada por PNG, com nome, visibilidade e opacidade. Pastas
  aninhadas por `ParentFolderId` (ou `AddFolder`).
- [x] **F46b — Modos de mesclagem.** Mapear os nomes do Krita para o `BlendMode` do DRAW (tabela
  explícita; desconhecido = Normal, com aviso no relatório de carga). Conferir com um arquivo que
  use Multiply, Screen, Overlay etc.
- [x] **F46c — Limites declarados.** Camadas vetoriais, de filtro, de preenchimento, clone e de
  arquivo, e máscaras que não são a de transparência, ficam de fora com **um aviso único ao abrir**
  (entregue em 2026-12-15): `KraReader::LoadFromFile` devolve uma linha por item em
  `DrawLoadReport::unsupported_items` e `ui/document/open_warnings.cpp` mostra a lista (até 12
  nomes) depois de o documento aparecer. Teste `KraReader`. O resto do documento abre; não se
  troca pela imagem mesclada. Animação e assistentes não são nós de camada e seguem sem aviso.

**O que já existe** (conferido no código em 2026-12-14):
- `io/kra_reader.cpp` + `io/kra_tile_decoder.cpp`, ligados ao `FileManager::OpenDocument` e ao
  filtro do diálogo Abrir. Ao contrário do que o ponto de partida supunha, as camadas do Krita não
  são PNG: são ladrilhos 64×64 em LZF ou crus (RGBA/RGBA16/GRAYA/GRAYA16); o XML é lido em `io/`,
  sem Qt.
- Abre dimensões, DPI, camadas de pintura, pastas aninhadas (recolhidas ou não), nome,
  visibilidade, opacidade, travar transparência, modos de mesclagem por tabela e máscara de
  transparência como máscara de camada (F25).
- Teste `KraReader` (conjunto `FileReaders`): `.kra` sintético com pasta, máscara, Multiply e
  ladrilhos NONE e LZF; e um zip corrompido falhando sem travar.
- **Falta:** o gate de `../`, arquivo gigante e abrir → pintar →
  salvar `.draw` com coop ainda não tem teste próprio.

**Gate de saída:**
- Um `.kra` com camadas e grupos abre com os mesmos pixels de cada PNG embutido (hash por camada),
  nomes, visibilidade, opacidade e modo de mesclagem; DPI e dimensões iguais ao XML.
- Zip corrompido, entrada faltando, nome com `../` e arquivo gigante falham com mensagem, sem
  alocar sem limite (respeitar o teto de RAM do topo e os limites do `ZipArchive`).
- Abrir o `.kra`, pintar e salvar em `.draw` funciona; o coop hospeda o documento aberto.
- G3 = 0 (motor sem Qt), G4 vazio, G5 vazio, G7 sem crescimento.

---

## F48 — Teclas modificadoras e botões da caneta configuráveis [EM ANDAMENTO — falta o teste na mesa]

Pedido de usuário em 2026-12-12 (mesa Huion H430P): "não é possível remover a tecla SHIFT ou
atribuir apenas a tecla SHIFT a outra coisa" e "não consegui configurar os botões da minha caneta
dentro do programa". Peso M. Não muda pixels do traço (GoldenReplay sem regenerar).

**Ponto de partida** (conferido no código em 2026-12-12):
- Modificadoras fixas no código: Shift = reta (pincel), somar seleção, proporção/passo de 15° no
  transformar; Ctrl = subtrair seleção, distorcer no transformar; Alt = conta-gotas temporário;
  Espaço = mão, Espaço+Ctrl = zoom ao arrastar, Espaço+Shift = girar ao arrastar
  (`canvas_pointer_handler.cpp`, `canvas_navigation_handler.cpp`, `canvas_tool_dispatcher.cpp`).
- A página Atalhos (F12) só grava combinações com tecla; modificador sozinho não é capturável.
- Botões laterais da caneta chegam como `RightButton`/`MiddleButton` do `QTabletEvent`. O do meio
  cai no pan por acaso (`space_mod` olha `MiddleButton`); o direito não é tratado e o canvas inicia
  um traço como se fosse a ponta.

**Decisões do usuário (2026-12-12):** tabela completa de modificadoras com os padrões de hoje;
botão da caneta que envia clique direito = **Nenhum** de fábrica, o do meio = **Mão** (como hoje).

**Sub-fases:**
- [x] **F48a — Modelo e persistência.** `ModifierSettings` (função → Nenhuma/Shift/Ctrl/Alt/Espaço)
  e `PenButtonSettings` (botão → Nenhum, Mão, Conta-gotas, Borracha enquanto segura, Zoom/Girar ao
  arrastar, Atalho do registro) em `io/`, sem Qt, num anexo próprio do `settings.bin` (padrão dos
  anexos F23b/F26/F37). Conflito recusado dentro do mesmo contexto (pintura, navegação,
  transformar, seleção); Mão e conta-gotas temporário valem em todos.
- [x] **F48b — Canvas lê a tabela.** Reta, conta-gotas, mão, zoom/girar, proporção/distorcer e
  somar/subtrair passam a consultar a tabela; padrões = comportamento atual (teste comparando).
- [x] **F48c — Botões da caneta.** Botão lateral nunca pinta; executa a ação escolhida enquanto
  segura (ou dispara o atalho no aperto).
- [x] **F48d — Preferências.** Seção "Teclas modificadoras" e "Botões da caneta" na página
  Atalhos, com restaurar padrões e aviso de conflito como na F12.
  *Entregue (2026-12-12):* `io/user_settings_input_io` (anexo `DRAWINP1`), `CanvasWidget::ModifierHeld`
  / `TempEyedropperHeld`, `CanvasPointerHandler::HandlePenButton`, `KeymapManager::Trigger` (ação
  de menu dispara a QAction) e a aba "Teclas e caneta" (`ui/preferences/input_preferences_page`).
  Ajuste de regra: o conta-gotas temporário divide tecla com transformar e seleção (a função da
  ferramenta vence, como no Clip Studio); só briga com a mão e a reta. Teste `PenButtonsUi`.
  **Falta:** confirmar numa mesa de verdade (Huion H430P) que os botões chegam como direito/meio.

**Gate de saída:**
- Padrões de fábrica = comportamento de hoje, exceto o botão direito da caneta (não pinta mais).
- Tirar o Shift da reta e pôr o Shift no conta-gotas funciona e persiste entre aberturas.
- Botão da caneta: Mão, Conta-gotas e Atalho (ex.: Desfazer) funcionam por evento de tablet no
  teste de UI; nenhum deles deixa traço.
- G3 = 0, GoldenReplay sem regenerar, Windows/Wine com o mesmo resultado.

---

## F49–F58 — Frentes novas registradas em 2026-12-12 [PLANEJADAS]

Sugestões do agente depois de ler o roadmap e conferir o código; o usuário pediu para registrar
todas em 2026-12-12. Nenhuma tem dependência obrigatória das outras. A ordem da tabela é a
prioridade sugerida (as três primeiras são as recomendadas). **Detalhar sub-fases e decisões antes
de começar cada uma**; os gates abaixo são o mínimo.

| Fase | Recurso | Peso | O que entrega | Cuidado |
|---|---|---|---|---|
| [x] F49 | **Curva de pressão global da caneta** | P/M | Ajuste da resposta da mesa para quem desenha, valendo para todos os pincéis | Antes do `StrokePoint` (I8); padrão = pixels de hoje |
| [x] F50 | **Abrir recente** | P | Lista dos últimos arquivos no menu Arquivo | Só preferência; arquivo sumido não trava |
| [x] F51 | **Girar e espelhar o documento** | M | Girar 90°/180° e espelhar a imagem inteira (não a vista) | Um passo de desfazer (I2/I3); máscara, umidade, Linework e seleção juntos; coop |
| [x] F52 | **Mesclar visíveis e achatar imagem** | P/M | Juntar as camadas visíveis, ou todas, numa só | Mesmo resultado do compositor (I6); um passo de desfazer; coop |
| [x] F63 | **Preenchimento por laço** | M | Desenhar uma forma à mão que já sai preenchida | Um passo de desfazer; borda com ou sem antisserrilhado declarada |
| [ ] F54 | **Formas** (retângulo, elipse, linha) | M | Arrastar para desenhar a forma com o pincel ativo | Passa pelo motor de pincel (I8), sem segundo rasterizador |
| [ ] F55 | **Presets de degradê** | P/M | Guardar e escolher degradês; mais de duas cores | Formato versionado; padrão = degradê de hoje |
| [ ] F56 | **Texto** | G | Escrever no canvas com as fontes do sistema | Fonte é do sistema: o mesmo texto pode sair diferente em outra máquina e no Wine |
| [ ] F57 | **Modo sem costura** (padrão repetido) | G | Pintar numa folha que se repete, para texturas e estampas | Mexe no carimbo do motor: goldens e medição |
| [ ] F58 | **Reamostrador próprio para o Ctrl+T** | M | Escalar/girar/distorcer sem depender do `QImage` | Muda os pixels do Ctrl+T de hoje (classe 3): antes/depois declarados |

F49 e F50 estão entregues e detalhadas em [`done.md`](done.md). A **F63** é a antiga F53 desta
lista: o número F53 ficou com o contorno de traço e de grupo, já entregue.

### F51 — Girar e espelhar o documento [ENTREGUE em 2026-12-15; coop em 2026-12-16]

**Entregue:** `Canvas::Reorient(CanvasOrientation)` em `core/canvas/canvas_reorient.cpp`
(`ReorientGrid`/`ReorientRect` em `canvas_grid_ops.hpp`; `LineworkModel::MapPositions` gira os
nós e o grid é rasterizado de novo); o item de desfazer é o mesmo retrato do redimensionar
(`CaptureCanvasSizeSnapshot` + `RecordCanvasResize` com o nome da operação, seleção anexada);
comando `CanvasSelectionHandler::ReorientCanvas`, fluxo `DocumentController::ReorientCanvas` e cinco
itens no menu Imagem (`actionGirarCanvasHorario`, `...AntiHorario`, `...180`,
`actionEspelharCanvasHorizontal`, `...Vertical`). **Decisões:** só a folha inteira (a camada ativa
sozinha já espelha pelo Ctrl+T); no coop fica bloqueado com aviso, como o redimensionar (F44d);
guias de perspectiva, régua e simetria ficam onde estão. **Gate:** `CanvasReorient` (destino de
cada pixel, idas e voltas bit a bit por hash com máscara, umidade e Linework, seleção, um item de
desfazer) e `CanvasReorientUi` (menu gira a folha, desfazer volta, espelho). **Coop
(2026-12-16):** decisão do usuário: na sala, girar/espelhar é **local** e não vai para os outros.
Para a folha não divergir da do anfitrião, o comando vira giro/espelho da **vista** de quem aplicou
(espelhar na vertical = espelhar na horizontal + girar 180°), com aviso na barra de status; a folha
e o histórico não mudam (`CanvasReorientUi` [2]). **Falta:** conferir no Wine.
**Clique direito no canvas (F51b, 2026-12-19):** o mesmo grupo ao alcance do desenho — `CanvasWidget`
emite `canvasContextMenuRequested` no soltar do botão direito sem arrasto (o arrasto de 4 px de
tolerância cancela; com traço aberto não abre, porque o direito também é o botão inferior da caneta)
e `StartMain::ShowCanvasContextMenu` monta o menu com `DocumentController::ReorientCanvas`, sem
duplicar caminho. O rastreio fica nos eventos do próprio `CanvasWidget` (o `canvas_pointer_handler.cpp`
já estava em 399 linhas, no teto): pressão guarda o ponto e recusa clique nascido em traço ou de
cópia de caneta; o soltar emite. O `contextMenuEvent` da plataforma é engolido para não abrir um
segundo menu. Espelhar/girar continuam valendo para a folha (na sala, só a vista). Gate:
`CanvasContextMenu` (no conjunto `ToolsUi`): clique direito abre, espelha e desfaz; arrasto com o
direito e clique esquerdo não abrem.
**Espelho ao cruzar a alça no Ctrl+T (F51c, 2026-12-19):** puxar uma alça de escala **através da
borda oposta** (ou um canto através do canto oposto, que dá 180°) agora vira a imagem de verdade. O
quadro já cruzava (as alças trocavam de lado), mas o conteúdo seguia pelo caminho rápido `image.scaled`,
que não espelha: saía esticado na caixa, sem inversão. Agora `DragCornerScale`/`DragEdgeScale`
(`transform_geometry.cpp`) avisam quando a escala fica ≤ 0 e o quadro passa a ser desenhado pela matriz
(`quadToQuad`, a mesma do girar/distorcer): a prévia e o confirmar espelham juntos, máscara incluída e
nas várias camadas (o `ComputePlacement` é um só). Matriz singular (alça solta exatamente em cima da
âncora) cai no caminho de 1 px em vez de apagar o conteúdo. Gate: `TransformMirror` (conjunto
`ToolsUi`) — escala comum não espelha; prévia e camada confirmada espelham ao cruzar; canto oposto dá
180°; quadro degenerado não perde o conteúdo.


**Ponto de partida:** "Espelhar horizontal" e "Girar 90°" do menu são da **vista**
(`ViewFlip`/`ViewRotateCw`, `ui/shortcuts/shortcut_actions.cpp`); `Canvas` não tem giro nem
espelho de documento. O redimensionar (F44) já tem o molde: `Canvas::ResizeCanvas` e um item de
histórico com grades, máscaras, umidade e Linework de todas as camadas (`CropCanvasData`,
`core/history_manager.hpp`).

**Entrega:** Imagem → Girar 90° horário/anti-horário, 180°, Espelhar horizontal/vertical, na folha
inteira. **Gate:** quatro giros de 90° (ou dois espelhos iguais) devolvem os mesmos pixels (hash);
um gesto = um item de desfazer com `Bytes()` medido; máscara, umidade, Linework e seleção acompanham;
largura e altura trocam no giro de 90°; nos dois lados do coop o canvas termina igual, ou a ação
fica bloqueada em sala e isso é declarado. **Decidir antes:** também para a camada ativa sozinha?
(o Ctrl+T já espelha uma camada).

### F52 — Mesclar visíveis e achatar imagem [ENTREGUE em 2026-12-13; coop em 2026-12-16]

**Entregue:** `MergeLayers` (`render/layer_merge.*`) e os itens "Mesclar Visíveis" e "Achatar
Imagem" no menu Camadas (atalhos editáveis `layer.merge_visible` e `layer.flatten`, sem tecla de
fábrica). As camadas à mostra são compostas por `Renderer::ComposeTileStraight` (sem segundo
compositor) numa camada raster nova, no topo da pilha; as de origem e as pastas que a operação
esvaziou saem. Um passo de desfazer (`HistoryManager::BeginBatch/EndBatch`) devolve a pilha inteira.
**Decidido:** em Mesclar visíveis as camadas ocultas ficam onde estavam; em Achatar elas são
descartadas e sobra uma camada só. Linework vira pixels. A camada nova é sempre uma camada nova
(não a ativa), sem tinta molhada. O papel não entra: a camada continua com transparência.
**Coop (2026-12-16, protocolo 8):** na sala os dois itens viram pedido ao Host (`LayerOpKind`
`MergeVisible`/`Flatten`). O Host roda o mesmo `MergeLayers` no documento oficial e difunde árvore,
dono e pixels, como a duplicata; a camada nova é de quem pediu. Só aceita se quem pede pode editar
**todas** as camadas que sairiam (`MergeConsumedLayerIds`: as de origem e as pastas que ficariam
vazias; ao achatar, todas); senão, recusa. Como "Mesclar abaixo" na sala, não entra no desfazer
cooperativo. Teste `CoopMergeSession` (convidado mescla, anfitrião achata: todos terminam com o
mesmo documento da operação local; sem permissão, recusa e nada muda).
Testes `LayerMerge` (mesma imagem antes e depois, com Multiplicar, recorte e grupo com opacidade)
e `GroupGesturesUi` [7] (itens de menu na janela real).

**Ponto de partida:** só existe "Mesclar abaixo" (`Canvas::MergeLayerDown`,
`HistoryManager::RecordMergeDown`, `actionMesclarAbaixo`).

**Entrega:** "Mesclar visíveis" (numa camada nova ou na ativa) e "Achatar imagem". **Gate:** a
camada resultante tem os mesmos pixels que o `Renderer` mostra para aquele conjunto (hash contra a
composição; sem segundo compositor, I6); modos de mesclagem, opacidade, clipping e grupos entram
no resultado; um passo de desfazer devolve todas as camadas; coop. **Decidir antes:** o que fazer
com camadas ocultas (descartar ou manter) e com Linework (vira raster).

### Laço do balde: fechar formas abertas [ENTREGUE em 2026-12-16]

Pedido do usuário: no modo Laço, uma forma quase fechada (abertura pequena na linha) ficava de fora,
porque a F23e desligava "Fechar vãos" no laço. Agora há a caixa **"Fechar formas abertas"**, que só
aparece no modo Laço (`BucketSettings::lasso_close_gaps`). Ela é gravada no bit alto do byte do gesto;
um build anterior lê esse byte como fora da faixa e volta ao Clique. Com a caixa ligada,
`ForEachSealedRegion` (`tools/bucket_detect.cpp`) veda o pintável **uma vez** para o laço inteiro. A
área vedada decide se a forma cabe no laço; a devolvida até a linha só pinta o que está dentro do laço.
Desligada, o laço é o mesmo de antes. Testes 5 e 6 de `BucketGestures`. Não medido num laço grande:
a vedação é um `SealGaps` sobre a caixa do laço, o mesmo custo de um clique com fechar vãos.

### F63 — Preenchimento por laço (era F53; o número ficou com o contorno, já entregue) [ENTREGUE em 2026-12-16]

**Entregue (2026-12-16):** quarto modo do Balde, **"Forma à mão (preenche o laço)"**
(`BucketGesture::Shape = 3`; um build anterior lê o 3 como Clique). Decisão: **borda suave**,
pedida pelo usuário. A cobertura vem de `tools/polygon_coverage.cpp`: regra par-ímpar (a do
`SelectPolygon`), exata na horizontal e com 16 subamostras na vertical, as arestas indexadas por linha.
A escrita é `WriteBucketCoverage`, ao lado da do balde: a cor transparente apaga em proporção, e
seleção, bloqueio e transparência bloqueada valem. `BucketTool::FillShape(..., antialias)`: sem
antisserrilhado, os mesmos pixels de laço de seleção + Preencher Seleção (hash no teste). A
interface sempre usa a borda suave; a borda dura continua sendo o caminho da seleção. Um gesto = um
passo "Preencher Forma"; o coop usa o delta de ladrilhos do balde (`CoopSubmitTransaction` no
`Finish`). Medição da cobertura: forma de ~3800 px com 6000 pontos num canvas 4000×4000, `-O2`, 192 ms
antes do índice por linha e 37 ms depois (mesma soma de cobertura). Teste `BucketShape` (conjunto
`ToolsUi`, 7 casos). Não conferido no Wine.


**Ponto de partida:** há o laço de **seleção** + `SelectionTool::FillSelection` (dois gestos) e o
laço do **balde** (F23e), que preenche áreas fechadas já desenhadas. Não há ferramenta em que a
forma traçada à mão já sai preenchida.

**Entrega:** ferramenta (ou modo do balde) que preenche o contorno desenhado ao soltar, com a cor
ativa e a borracha/transparência. **Gate:** um gesto = um item de desfazer; mesmo resultado de
"laço + preencher seleção" quando sem antisserrilhado (hash); coop pelo delta de ladrilhos que o
balde já usa. **Decidir antes:** borda antisserrilhada (a seleção do DRAW é binária).

### F54 — Formas (retângulo, elipse, linha)

**Ponto de partida:** existem a forma automática (F26, `brush/stroke_auto_shape.hpp`, reconhece
depois do traço), a reta com Shift (`CanvasStrokeHandler::DrawStraightLine`) e as ferramentas
Linha/Curva do Linework (vetor). Não há ferramenta raster de forma.

**Entrega:** arrastar define a forma; ao soltar, o **pincel ativo** percorre o contorno (como a
F26 e a reta com Shift fazem), com opção de preencher. Shift = proporção. **Gate:** o contorno é
um traço do motor (mesmos pixels de alimentar os mesmos pontos, I8); um item de desfazer; coop
pelos mesmos caminhos do traço. Reaproveitar a geometria da F26 em vez de duplicar.

### F55 — Presets de degradê

**Ponto de partida:** `GradientTool::Apply` recebe só cor inicial, cor final e tipo
(`tools/gradient_tool.hpp`); não há paradas intermediárias nem biblioteca.

**Entrega:** degradê com várias paradas (cor e posição), editor simples e presets guardados.
**Gate:** degradê de duas paradas = pixels de hoje (hash); presets persistem e entram no pacote da
biblioteca (F40) se ela existir; formato versionado. **Decidir antes:** dithering (faixas em
degradê longo) entra aqui ou fica de fora.

### F56 — Texto

**Ponto de partida:** não há ferramenta de texto (`TextTool`/`text_tool`: nada em `src/`).

**Entrega mínima:** digitar, escolher fonte, tamanho e cor, posicionar e **rasterizar** numa camada
ao confirmar. Texto reeditável depois exige modelo no documento (`.draw` versionado, I10) e fica
como segunda etapa. **Gate:** um item de desfazer; rasterização em `ui/` ou `tools/` (o motor
segue sem Qt, G3 = 0); coop pelo delta de ladrilhos. **Limite a declarar:** fontes são do sistema,
então o mesmo texto pode sair diferente em outra máquina e no Wine.

### F57 — Modo sem costura (padrão repetido)

**Ponto de partida:** o carimbo resolve os ladrilhos tocados em `CollectDabTileWorkItems`
(`brush/brush_ink_dynamics.hpp`) sem noção de folha que se repete; o canvas mostra uma folha só.

**Entrega:** com o modo ligado, o que passa de uma borda reaparece na oposta e a vista mostra a
folha repetida. **Gate:** modo desligado = pixels de hoje (GoldenReplay sem regenerar); ligado, um
traço que cruza a borda emenda sem falha (teste por hash das faixas das duas bordas); custo do
carimbo medido antes/depois. **Risco:** mexe no caminho quente do motor; é a frente mais cara desta
lista.

### F58 — Reamostrador próprio para o Ctrl+T

**Ponto de partida:** o confirmar do Ctrl+T captura a região num `QImage` e reamostra com
`QImage::scaled`/`transformed` (`tools/transform_tool.cpp:149-150`). A captura guarda cor **não**
pré-multiplicada num formato marcado como pré-multiplicado (`tools/transform_capture.cpp:62`).

**Entrega:** reamostragem própria, determinística, por ladrilho de destino (mapeamento inverso),
com pré-multiplicação correta e servindo também à máscara. **Gate:** identidade = mesmos pixels;
escala e giro comparados com o de hoje, com a diferença medida e declarada; mesmo resultado no
Linux e no Wine (hash); tempo e pico de RAM medidos numa camada de 4000×4000. **Por que importa:**
é a base da F39c (várias camadas com a mesma geometria, uma por vez) e do nó não destrutivo
adiado, e é o candidato a resolver a borda escurecida registrada nas pendências.

---

## F59 — Pressão da caneta sem Windows Ink (WinTab) [EM ANDAMENTO — falta o teste na mesa]

Pedido de usuário em 2026-12-14 (mesa Gaomon MK10 Pro): com "Enable Windows Ink" desmarcado no
driver (recomendação comum para outros programas), o DRAW recebe a caneta como mouse e a pressão
fica fixa em 1.0. Peso P. Não muda pixels do traço (GoldenReplay sem regenerar).

**Ponto de partida:** o Qt 6 no Windows lê a mesa por WM_POINTER (Windows Ink) por padrão; WinTab
(`wintab32.dll`) só é aberto quando o app pede. O DRAW nunca pedia, então o caminho do
`QTabletEvent` → `StrokePoint` → pincel existia, mas sem fonte de pressão nesse cenário.

**Entrega:** `InputSettings::use_wintab` no anexo de entrada do `settings.bin` (v2, no byte de
opções que era reservado; o layout e a versão não mudam e leitor antigo segue lendo) e a caixa
"Usar WinTab" em Preferências → Teclas e caneta, visível só no Windows. `ApplyUserSettings` chama
`ApplyWinTabPreference`, que usa
`QNativeInterface::Private::QWindowsApplication::setWinTabEnabled` depois do `QApplication`;
`draw_ui` liga `Qt6::GuiPrivate` apenas em `WIN32` (fora do Windows a função é vazia, G3 = 0).

**Gate:** padrão (desmarcada) = comportamento de hoje; fora do Windows nada muda e a opção nem
aparece; marcada no Windows com "Enable Windows Ink" desmarcado, a pressão volta; a escolha
persiste entre aberturas; GoldenReplay sem regenerar; build Linux e Windows/Wine verdes.

**Falta:** confirmar numa mesa Windows de verdade que a pressão volta com o WinTab e que o traço
não duplica quando o driver entrega as duas APIs (nesse caso, manter Windows Ink ligado e a opção
desmarcada).

---

## F60 — Quadro de referências estilo PureRef [EM ANDAMENTO — primeira versão entregue; falta conferência visual]

Pedido de usuário em 2026-12-14: a janela de referência da F29 guarda uma imagem só; ele quer algo
como o PureRef — colar várias imagens, navegar livremente pelo quadro, zoom no cursor, ajustar/100%
e pegar cor. Peso M. A janela não é documento: nada entra em camada, histórico ou exportação (I7).

**Decisões do usuário (2026-12-14):** quadro livre com imagens soltas, cada uma móvel e
redimensionável/rotacionável; **sem persistência** por enquanto (a janela começa vazia a cada
sessão).

**Subfases:**
- [x] **F60a — Modelo do quadro.** `ui/dialogs/reference_board` (Qt, mas fora do documento): itens
  com imagem, centro, escala e giro próprios; teste de acerto (hit test), cor no ponto e caixa
  envolvente. Sem camada, sem histórico, sem `Canvas`.
- [x] **F60b — Várias imagens.** Abrir vários arquivos, colar da área de transferência (imagem ou
  arquivos) e arrastar arquivos para a janela. Aceita PNG/JPG/BMP/WebP/GIF e extrai a imagem
  achatada (`mergedimage.png`/`preview.png`) de **.kra** e **.ora**. A primeira imagem cai no centro
  da vista; o lote entra em fila e o quadro se ajusta para mostrar tudo.
- [x] **F60c — Navegação.** Arrastar o fundo move o quadro; arrastar uma imagem move a imagem;
  roda dá zoom no ponto do cursor; botões **Ajustar** (ver tudo) e **100%**; botões de girar o
  quadro quando nada está selecionado. Sem atalho de teclado novo (só mouse e botões), conforme a
  regra da F12.
- [x] **F60d — Transformar imagem.** Clique seleciona e traz para a frente; **Ctrl+roda** muda o
  tamanho da imagem sob o cursor (o ponto sob o cursor fica parado); **Ctrl+Shift+roda** gira a
  imagem; os botões Girar agem na imagem selecionada; **Remover** apaga a selecionada.
- [x] **F60e — Conta-gotas e acabamento.** O botão **Pegar cor** e **Alt+clique** pegam a cor da
  imagem mais à frente no ponto, considerando escala e giro; dica na janela; menu Visualização
  passa a chamar **Referências**.

**Gate:** com uma imagem, o comportamento da F29 continua (zoom/giro/conta-gotas e teste
`ReferenceImage`); várias imagens podem ser abertas/coladas/arrastadas e movidas; zoom mantém o
ponto sob o cursor; Ajustar mostra todas; conta-gotas pega a cor da imagem de cima; fechar a janela
não toca em camadas/histórico; G3 = 0; build Linux e Windows/Wine verdes.

**Falta:** conferência visual/manual numa sessão real (arrastar com mouse de verdade, muitas
imagens, telas pequenas). Persistência do quadro ficou fora desta versão.

---

## F61 — Plugins e SDK [PLANEJADA — decisões em aberto]

Pedido do usuário em 2026-12-15: "a opção de usuário pôr plugin; criar um SDK, criar plugins".
Peso G, em etapas. É viável: o motor já é uma biblioteca sem Qt (`draw_engine`, G3), os filtros
já são funções sobre `Canvas` + `Layer` (`filters/filter_runner.hpp`) e pincéis, temas e paletas
já são arquivos que a pessoa instala. O que não existe é uma fronteira **estável e pública**:
hoje tudo é C++ interno, que muda a cada fase.

**O que "plugin" pode significar aqui, do mais barato ao mais caro:**

| Tipo | Exemplo | O que exige |
|---|---|---|
| Pacote de dados | pincéis, texturas, temas, paletas, atalhos num arquivo só | Quase nada novo: os formatos existem (`.drawbrushes`, temas). Falta o pacote único, a tela de instalar/remover e a pasta do usuário |
| Filtro | desfoque, ruído, ajuste de cor feito por terceiros | Uma interface estável: recebe ladrilhos e parâmetros, devolve ladrilhos. Entra como UM passo de desfazer (I2/I3) |
| Formato de arquivo | abrir/exportar um formato novo | Interface de leitor/gravador sobre a estrutura de camadas; relatório do que não abriu, como PSD/KRA |
| Ferramenta ou painel | ferramenta nova na barra, painel acoplável | Expor eventos do canvas e a interface: é onde a API mais cresce e mais quebra |
| Pincel programável | carimbo calculado por código do plugin | Mexe no motor de pincel: determinismo (I8), goldens e coop |

**Como o plugin roda (decisão principal, em aberto):**
- **Script embutido (Lua ou similar)**: roda igual em Linux e Windows, não precisa de compilador,
  dá para limitar o que ele alcança (sem disco, sem rede) e para o tempo dele. Mais lento por
  pixel; filtros pesados pedem funções prontas do motor (percorrer ladrilhos em C++, a conta em
  script). Dependência nova, no build Windows também.
- **Biblioteca nativa (.so/.dll) com interface em C**: velocidade total. Custo: o autor compila por
  sistema; um plugin que quebra derruba o DRAW e o trabalho não salvo; roda com todos os poderes
  do usuário. Interface em C, versionada, nunca classes C++ (o layout delas muda de compilador
  para compilador e de versão para versão).
- **Processo separado**: plugin que quebra não derruba o programa. Custo alto de copiar ladrilhos
  de um lado para o outro; só compensa para trabalho demorado.

Recomendação de partida: pacote de dados primeiro (valor imediato, risco quase nulo), depois
filtros por script. Biblioteca nativa só se o script provar que não dá conta.

**Riscos que valem para qualquer caminho:**
- **Interface pública é promessa.** Depois de publicada, mudar quebra o plugin dos outros. Começar
  pequena, com número de versão, e só crescer.
- **Coop e replay (I8).** Um plugin que altera pixels precisa dar o mesmo resultado em todas as
  máquinas da sala, e todos precisam tê-lo instalado na mesma versão. Primeira versão: efeito de
  plugin vai pela rede como pixels prontos (ladrilhos), não como comando; ou plugins ficam
  desligados dentro de uma sala.
- **Segurança.** Código de terceiros rodando na máquina de quem desenha. Script com acesso
  limitado reduz muito; biblioteca nativa não tem como limitar. Aviso claro ao instalar.
- **Desfazer e memória.** O plugin não escreve no documento direto: trabalha numa transação
  (`DocumentTransaction`), que vira um passo de desfazer e pode ser cancelada.
- **Regra 4 e desempenho.** A interface entrega ladrilhos inteiros, não pixel por pixel.
- **Travar o programa.** Plugin demorado roda fora da thread da interface, com progresso e cancelar.

**Etapas (nesta ordem):**
- [ ] **F61a — Pacote de recursos.** Um arquivo que junta pincéis, texturas, temas, paletas e
  atalhos; tela Preferências → Extensões para instalar, ligar/desligar e remover; pasta do
  usuário por sistema. Sem código de terceiros.
- [ ] **F61b — Decidir como o código roda.** Protótipo de um filtro simples por script e o mesmo
  por biblioteca nativa; medir tempo num documento 8000² e o trabalho de manter cada um nos dois
  sistemas. Sai daqui a decisão, registrada num ADR.
- [ ] **F61c — Filtros por plugin.** Interface versão 1: descrição dos parâmetros (o DRAW monta o
  diálogo), prévia, aplicar numa transação. Menu Filtros lista os instalados.
- [ ] **F61d — SDK.** Documentação da interface, dois exemplos completos, modelo de projeto e um
  comando que valida o plugin antes de distribuir.
- [ ] **F61e — Formatos de arquivo por plugin.** Leitor/gravador sobre a estrutura de camadas.
- [ ] **F61f — Ferramentas e painéis.** Só depois de a interface de filtros ter passado por uso
  real; é a parte que mais amarra a evolução do programa.

**Fora da primeira versão:** pincel programável, loja/galeria de plugins, atualização automática
de plugin, plugin que muda o formato `.draw`.

**Decisões em aberto (do usuário):**
- Script, nativo ou os dois?
- Plugin dentro de sala coop: desligado, ou efeito enviado como pixels?
- Licença do SDK e se plugin pago é permitido.

**Gate de saída (por etapa):** plugin com defeito não derruba o programa nem corrompe o documento;
aplicar e desfazer devolvem os mesmos bytes; a suíte e os goldens não mudam com nenhum plugin
instalado; funciona no Linux e no Windows.

## Pendências herdadas de fases concluídas

Itens que continuam abertos. O contexto de cada um está em [`done.md`](done.md).

- [ ] **F38** (grupos aninhados, entregue): falta uma sessão de coop com grupo dentro de grupo
  (ocultar o de cima e desfazer nos dois lados). Pintar numa camada dentro de um grupo oculto
  continua permitido: as ferramentas olham só o olho da própria camada.
- [ ] **Importar brush** (`.sut`, Clip Studio) — peso G. O `.sut` é um arquivo SQLite (tabelas de
  parâmetros + ponta PNG embutida): exige ler SQLite (dependência nova, também no build Windows) e
  mapear parâmetros sem documentação aberta.
- [x] **F14 (coop), desfazer na sala** — **corrigido em 2026-12-17**, a partir do relato do
  usuário ("às vezes não funciona, depende da ação"). Dois defeitos: (1) o anfitrião guardava os
  últimos 64 commits da sala inteira, então com mais gente pintando o traço de um saía da fila
  pelo trabalho dos outros e o `Ctrl+Z` voltava como conflito — agora são 64 **por participante**
  (`kMaxUndoRecordsPerAuthor`), com teto de 1024 ladrilhos guardados (256 MiB; passa do teto, sai
  o registro mais antigo de quem mais guarda); (2) edição de Linework de um convidado entrava na
  fila de desfazer dele sem o anfitrião saber desfazê-la, e o `Ctrl+Z` seguinte era gasto num
  pedido recusado — agora fica fora da fila (`CoopReplica::Apply`). Teste `CoopUndoQuota`
  (conjunto `CoopModel`). **Segue sem desfazer na sala:** estrutura de camadas e Linework (o
  `Ctrl+Z` passa por cima). Não medido: memória do anfitrião com a fila cheia numa sala real.
- [ ] **F14 (coop), peso do commit na rede** — medido em 2026-12-17 com
  `coop_commit_size_probe` (Debug, por participante, ladrilho de 256 px): caneta de 12 px em
  camada vazia 28,0 KB (6 ladrilhos); **a mesma caneta sobre pintura 1 219 KB**; pincel de 180 px
  sobre pintura 3 072 KB (15 ladrilhos); imagem colada do tamanho da folha 13 193 KB (64
  ladrilhos). Hoje cada ladrilho tocado vai inteiro (zlib 1) para todos, inclusive de volta ao
  autor. Candidatos medidos: mandar só a diferença para a versão anterior (XOR + zlib 1) — caneta
  sobre pintura **48,8 KB** (25 vezes menos), pincel grande 931 KB (3,3 vezes menos), imagem
  colada sem ganho; zlib 6 — 23 % a 27 % menos em tudo que é pintura, com mais tempo de
  compactação (não medido). Candidato não medido: não devolver os ladrilhos ao autor (só a
  versão e um hash). Qualquer um deles muda o formato do `COMMIT_TILE` (versão nova do protocolo).
  - *Entregue (2026-12-17), a pedido do usuário: commit de traço só com a diferença*, dentro do
    protocolo 9 (que ainda não tinha saído). Regras em `agents/16_coop_protocol_spec.md`. O
    anfitrião decide por ladrilho (`CoopAuthority::SharedPrevious`): o retrato de antes do traço
    só serve de base se todos têm esse conteúdo. O convidado aplica sobre a base oficial
    (`CoopReplica::OfficialBase`) e confere o CRC; se não fecha, pede a camada de novo.
  - *Medição depois (mesma sonda, agora chamando `EncodeCommitPixels`, Debug, por participante):*
    caneta de 12 px sobre pintura 1 219 088 B → **48 762 B** (compactar no anfitrião: 6,53 ms →
    0,99 ms); pincel de 180 px sobre pintura 3 071 958 B → **930 734 B** (15,66 ms → 5,16 ms);
    caneta em camada vazia e pintura nova na folha toda: iguais a antes (vão inteiros). Na sala de
    verdade do teste `CoopCommitDiff` (camada de ruído, caneta de 12 px, 3 ladrilhos): 27 530 B
    contra 815 322 B inteiros.
  - *Verificado:* `CoopCommitDiff` (conjunto `CoopLoopback`, anfitrião e dois convidados): traço
    de convidado e de anfitrião iguais ao traço sem rede, todos os ladrilhos como diferença, sem
    pedido de camada; dois traços seguidos sem esperar a sala; dois convidados no mesmo ladrilho ao
    mesmo tempo (vai inteiro, sem pedido de camada); quem entra com um traço pela metade recebe
    esse traço inteiro; ladrilho adulterado num convidado → a diferença não fecha, um pedido de
    camada, e ele termina igual. O resto da suíte de sala roda com a diferença ligada. CTest 53/53
    (141 testes).
  - *Entregue depois (2026-12-17, protocolo 10), a pedido do usuário:* o autor recebe só uma
    confirmação com CRC; ladrilho ultrapassado sai da fila; desfazer e refazer vão como diferença;
    quem não fecha o CRC pede só os ladrilhos dele. Regras em `agents/16_coop_protocol_spec.md`;
    código em `net/coop_host_commit.cpp`, `CoopAuthority::Undisturbed`, `CoopReplica::ResolveTile`.
  - *Medição* (`coop_queue_probe`, 1000 kbit/s e 30 ms por sentido simulados, folha de 4 ladrilhos
    de ruído; bytes do anfitrião para o convidado e tempo até a fila esvaziar):
    8 traços do convidado 1 208 430 B / 13,3 s → **1 272 B / 0,2 s**; convidado cola a folha
    2 250 290 B / 36,2 s → **399 B / 12,0 s** (o que sobra é a subida dele); 1 desfazer 524 850 B /
    6,0 s → **23 632 B / 0,3 s**; 7 desfazeres seguidos 4 353 633 B / 46,6 s → **170 600 B / 2,1 s**;
    8 traços do anfitrião iguais (214 KB). Folha refeita 6 vezes: 6 742 622 B de ladrilhos sem a
    limpeza → 1 407 605 B no fio. Cursor durante envio pesado e ligação direta: iguais a antes.
  - *Achado no caminho, corrigido:* a conferência periódica comparava a camada com edição ainda a
    caminho (ou com um traço aberto no anfitrião), não batia e pedia a camada inteira. Parte grande
    do "antes" acima era isso.
  - *Verificado:* `CoopQueue` (conjunto `CoopLoopback`, anfitrião e dois convidados): confirmação só
    para o autor; prévia adulterada pede um ladrilho; 12 edições seguidas com fila cheia e para quem
    caiu e voltou; desfazer como diferença; conferência constante sem pedido à toa e ainda achando
    divergência de verdade. Tirando cada proteção da conferência, o teste falha. `CoopLiquify`: a
    confirmação não toca mais na prévia do gesto seguinte.
  - *Segue aberto:* delta (balde, mover, filtros, liquify, colar) vai inteiro para quem assiste;
    zlib 6 não foi adotado; a fila do convidado para o anfitrião não é limpa. Não medido: sala real
    pelo relay, Wine, tempo do CRC no convidado.
- [x] **F30, cores recentes** — **melhoradas em 2026-12-17**, a pedido do usuário ("melhorar o que já
  temos"): antes só o conta-gotas, a referência e as amostras anotavam a cor. Regras em
  `agents/09_color_system_specialist.md`. A aba agora vira painel próprio (`DockRecentColors`,
  `WindowLayoutBuilder::PlaceRecentColors`). *Achado no caminho, corrigido:* a gravação atrasada das
  preferências (balde, cores, arquivos recentes) regravava o arquivo inteiro com a memória da
  janela e apagava o que outra janela aberta tinha gravado (`UserSettingsStore::SaveDelayedFields`
  agora lê o disco e troca só os campos dela). Testes `RecentColorsUi` e caso 8 de `UserSettings`.
  CTest 55/55 (145 testes). *Limite:* com duas janelas, a lista de recentes é a da última que gravou.
  *Corrigido em 2026-12-19* (relato: o painel "flicava" ao encolher até aparecer a barra vertical):
  `ColumnsThatFit` contava a largura do **viewport**, que estreita com a barra → menos colunas →
  mais altura → barra de novo; agora usa a largura do `QScrollArea` com a barra sempre descontada,
  e os `Refresh` disparados por `Resize` são coalescidos num por turno do event loop. Teste [4] de
  `ColorPalette`: falha com o código antigo (amostras ocultas/barra oscilando), passa com o novo.
- [x] **Painel de histórico** — **entregue em 2026-12-17**, a pedido do usuário
  (`ui/document/history_panel_widget.*`; comportamento em `agents/07_gui_ergonomics_architect.md`).
  Lê as pilhas do `HistoryManager` (`UndoItems`/`RedoItems`, só leitura) ou, numa sala, os passos do
  participante (`CoopSession::OwnHistory`; `CoopUndoUnits` guarda nome e camada). Ir a um passo
  aplica todos de uma vez e recompõe uma vez (`CanvasWidget::GoToHistoryStep`). O passo do traço
  passou de "Traço" para o nome da ferramenta. Teste `HistoryPanelUi` (janela real e sala entre duas
  janelas). CTest 54/54 (144 testes). *Limites:* na sala os passos são pedidos um a um ao anfitrião;
  fechar e reabrir o painel pelo menu o põe de novo em aba com Camadas, se estiver na mesma coluna;
  sem miniaturas.
- [x] **F14 (coop), cursor e ping presos atrás dos ladrilhos** — **corrigido em 2026-12-17**, a
  pedido do usuário (o HUD mostrou "Rede: 28539 ms" numa sala pelo relay do Tailscale). Tudo ia
  por uma fila só, em ordem. Agora a conexão tem duas pistas (regras em
  `agents/16_coop_protocol_spec.md`): cursor, ping/pong e a prévia do traço dos outros passam à
  frente; quadro grande viaja em pedaços de 16 KiB (mensagem `FRAGMENT`, dentro do protocolo 9); o
  buffer de envio do sistema fica limitado.
  - *Medição* (`coop_slow_link_probe`, anfitrião e convidado no mesmo processo por um fio
    simulado de 1000 kbit/s e 30 ms por sentido, edição de 12 ladrilhos de ruído = 3 371 412 B,
    cursor do anfitrião a cada 100 ms durante o envio): atraso mediano do cursor **18 166 ms →
    1 496 ms**; pior **36 083 ms → 2 064 ms**; maior ping mostrado 36 155 ms → 1 790 ms; a edição
    leva o mesmo tempo (36,2 s → 36,6 s). Ligação direta, 48 ladrilhos (13 485 406 B): 128 ms →
    130 ms. Só a prioridade, com quadro inteiro e buffer limitado: mediana 3 212 ms, pior 5 138 ms.
  - *Achado no caminho, corrigido:* um gesto em várias camadas chega commit a commit, e o
    `Ctrl+Z` era aceito com só o primeiro confirmado (desfazia meio gesto). Já existia; a fila em
    pedaços alargou a janela e `CoopLiquify` passou a falhar sob carga (11 de 12 rodadas). Agora o
    convidado só oferece desfazer com o gesto inteiro confirmado (`CoopUndoUnits::LastComplete`);
    depois disso, 10 de 10 rodadas sob carga e a suíte três vezes seguidas, sem falha.
  - *Verificado:* `CoopConnectionLanes` (conjunto `CoopLoopback`): ordem e integridade de quadros
    pequenos e grandes, urgente chega antes do grande enviado antes dele, sem política tudo em
    ordem, fechar entrega o que esperava, cinco formas de pedaço inválido derrubam a conexão.
    CTest 53/53 (142 testes).
  - *Limites:* o buffer limitado reduz a vazão em conexão de ida e volta longa (perto de 1 a
    2 MB/s com 60 ms), também para o documento de quem entra — aplicar o limite só depois da
    entrada deixou passar mais de 1 MB à frente do cursor na sonda, por isso ficou desde a conexão;
    o fio da sonda é simulado (repasse local), não é o relay de verdade; os pontos do traço do
    convidado continuam na pista comum (são do fluxo confiável); sobra cerca de 1,5 s de atraso do
    cursor a 1 Mbit/s, que é o que cabe no buffer do sistema.
- [ ] **F8**: editar 1 nó com área suja ampla custa 104,8 ms; cachear as amostras por traço.
- [ ] **F8**: Eraser por segmento, mover/transformar Linework.
- [x] **F8**: SelPen/SelErs — **entregue em 2026-12-13** como Caneta de Seleção e Borracha de
  Seleção (`ToolId::SelectPen`/`SelectEraser`, no fim do enum porque o valor é persistido).
  `core/selection_stroke.*` transforma o caminho em máscara de borda dura (por ladrilho, limitada
  ao canvas); `tools/selection_tool.*` reaproveita o fluxo do laço (um passo de histórico por
  traço, `Selection::Combine` ao soltar); prévia em `ui/canvas/canvas_selection_preview.*`. O
  tamanho vem do slider do painel, guardado por ferramenta como nos pincéis; as outras linhas do
  painel ficam escondidas. Testes `SelectionStroke` e `SelectionBrushUi`; CTest 108/108.
  **Limites declarados:** borda dura (a seleção não tem meio-termo); sem pressão nem
  estabilizador (o seletor de estabilizador aparece no painel, mas não age nessas ferramentas);
  a seleção só se atualiza ao soltar (durante o arrasto aparece a faixa do traço).
- [ ] **F12**: atalhos fixos do canvas fora do registry (Espaço para pan etc.).
- [x] **F12**: dicas de tecla da faixa de ferramentas fixas — **entregue em 2026-12-20**. Antes as
  teclas eram texto fixo em `kStripFixedTools` (`[V]`, `[B]`, `[A]`, `[J]`...), que mentia depois de
  um remapeio e ainda anunciava teclas sem bind de fábrica (A, J). Agora `FixedToolTooltip` lê as
  sequências ativas do `ShortcutRegistry` por ação e `StartMain::ApplyUserSettings` reatualiza os
  tooltips ao trocar as preferências. Espaço (pan) segue descrito entre parênteses: é modificadora
  reservada, não ação do registry. Gate: `ShortcutsUi` [8] (dicas de fábrica, remapeio de Pincel e
  Borracha, volta ao padrão), `BrushUi` e `ToolsUi` verdes, CTest 58/58; G1/G1c/G2/G3/G3b/G4 sem
  mudança, G5 sem arquivo novo acima de 400, G7 sem crescimento.
- [x] **F20**: Dedo e Desfoque sobre área vazia alocavam ladrilhos e faziam o carimbo inteiro sem
  mudar nenhum pixel — **corrigido em 2026-12-15** (`StampCannotChangeEmptyTile` em
  `brush/brush_ink_dynamics.cpp`). O desfoque pula o ladrilho vazio quando os quatro vizinhos também
  estão vazios (um vizinho com conteúdo lê esse ladrilho na borda, então ali ele continua sendo
  criado); o dedo pula quando o patch não carrega tinta nenhuma (`SmudgeAccumulator::HasInk`), que
  é o traço que começou no vazio. Teste `EmptyAreaStamp` (conjunto `BrushStrokeEngine`): hashes
  gravados com o motor de antes continuam iguais; no cenário de teste o traço só no vazio deixava
  8 ladrilhos alocados e agora deixa os 4 do conteúdo. **Tempo do traço não medido.** Fora: dedo
  com mistura perceptual/pigmento ou tinta própria, e dedo que já carregou tinta e entrou no
  vazio (o patch dilui mas nunca zera).
- [ ] **F23**: teste de sala (coop) de ponta a ponta para o balde.
- [ ] **Ctrl+T e Mover** (achados na análise da F39 em 2026-12-12, **por leitura do código; nenhum
  foi reproduzido em teste**):
  - ~~o confirmar do Ctrl+T resolvia a camada por `canvas.ActiveLayer()` na hora~~ — **corrigido
    em 2026-12-15**: o gesto guarda o id da camada (`TransformTool::TargetLayerId`) e confirmar,
    cancelar e o desfazer valem para ela. Reproduzido antes de corrigir: com o código antigo o
    teste 6 do `LayerMaskUi` mostra a transformação caindo na outra camada;
  - ~~o Ctrl+T não transformava a máscara nem a umidade~~ — **corrigido em 2026-12-15**: a máscara
    vai junto com a mesma matriz (`CaptureLayerPlanes`/`PlaceLayerMask` em
    `tools/transform_capture.*`), numa camada ou em várias, e entra no mesmo passo de desfazer
    (teste 5 do `LayerMaskUi`). A tinta molhada do trecho **seca** (o plano de umidade guarda
    relógio, não cor, e não tem como ser reamostrado), também com desfazer; não há teste próprio
    para a umidade;
  - ~~o desfazer do Mover não devolvia a máscara~~ — **corrigido na F25** (o item leva os
    ladrilhos da máscara; teste `LayerMaskUi`). A **umidade** continua fora do item do Mover;
  - a borda provavelmente escurece ao escalar ou girar, porque a reamostragem do Qt mistura cor não
    pré-multiplicada com vizinho transparente (inferência; medir antes de afirmar — ver F58).
  Primeiro passo: um teste que reproduza cada um; só então corrigir.
- [ ] **F29**: arrastar um arquivo para dentro da janela de referência (hoje só "Abrir..."); entra
  na F41a.
- [ ] **Óleo Real médio: a absorção é o gargalo** (medido em 2026-12-18, `--bench
  sweep_oil_real_mid`: 600 px, 3840×2160, 60 eventos, 329 carimbos de 2,4 ms). 60% do traço é
  `SmudgeMixPatch::Update` (absorver a tinta sob a ponta) e 39% é pintar; no pincel de 5000 px a
  proporção se inverte (29% e 70%). A absorção rende 4,5× com 12 núcleos (a pintura, 9,6×): por
  carimbo ela mexe em ~64 MB (patch de 28 bytes por célula mais o cache por posição) e as threads
  disputam memória. **Feito:** divisão dinâmica das linhas entre as threads (ver `done.md`), −9 a
  −12% no traço. **Sem ganho, medido:** não atualizar os cantos do patch que a ponta nunca
  amostra (−4%), threads em espera ativa. **O que sobra** exige mexer em menos dados por carimbo
  e muda pixels (absorver em resolução menor acima de certo tamanho de ponta): só com comparação
  visual e goldens regenerados com auditoria. O laço do dedo comum (`smudge_source.cpp`) ainda
  usa fatias fixas e não foi medido.
  **Medido em 2026-12-19 (o fundo do cenário e o cache por posição):** o cenário rápido enchia cada
  ladrilho com uma cor chapada, e isso fazia o cache de codificação por posição acertar quase 100%.
  Dois fundos texturizados determinísticos (`sweep_oil_real_mid_tex`, paleta local pequena, e
  `..._mid_tex_hf`, cor quase única por pixel) custam **+3 a +5%** (mediana 602 → 618 e 619 ms): o
  número antigo era otimista em só ~20 ms. **E o cache por posição se paga:** desligá-lo
  (`kMaxEncodedCacheCells = 0`, byte-idêntico por construção, medido e revertido) dá **681 ms** no
  chapado (+13%), **893 ms** no liso (+44%) e **905 ms** no granulado (+46%) — sem ele o custo do
  traço passa a depender da paleta da arte. Logo, encolher o estado do patch não pode vir de jogar
  fora os 28 B por célula: sobra quantizar as bandas (24 → 12 B, `int16`), o que muda pixels e pede
  auditoria de golden.
  **Quantização `int16` das bandas: medida e recusada (2026-12-19).** Feita atrás de macro
  (`DRAW_SMUDGE_BAND_INT16`, build próprio, medido e revertido): 48 → 32 B por célula e o patch de
  600 px de 34,9 → 23,3 MB, com erro de ±1 no canal. **Custo:** +12% no chapado (mediana 685 contra
  613 ms em 5 rodadas intercaladas) e +14% no granulado (719 contra 630); `perf stat` mostra +17% de
  instruções (96,8 contra 82,4 G), quase tudo nas conversões `uint16`→`float` por célula. A
  hipótese do L3 também não fechava: `cells_` sozinho já tem 20 MB, então o patch nunca cabia nos
  32 MB do CCD de qualquer jeito, e o ganho de bytes não paga a aritmética. **Auditoria de pixel**
  (dumps `--dump-canvas` + `Program/scripts/compare_canvas.py`): 0,19% dos canais e 0,75–0,78% dos
  pixels mudam, sempre ±1, alfa intacto. Descartada: o traço fica mais lento *e* deixa de ser
  byte a byte. O que resta para o estado do patch é layout (separar chaves de valores), não
  precisão.
- [ ] **Mistura de cor**: o dedo pigmento ainda custa ~1,8× o Normal. Próximo: `DecodeMix` em lote
  (SIMD), bit a bit. **Tentativa recusada em 2026-12-09**: memo exato de `DecodeMix` teve ~28% de
  acerto, e o custo de montar a chave comeu o ganho.
- [ ] **Dedo gigante lento**: a memória foi resolvida, mas um traço curto de 5000 px levava 7–40 s na
  última medição. **2026-12-18, primeira parte feita** (ver `done.md`, "Óleo gigante: a leitura fora
  da folha"): riscar de ponta a ponta uma folha 3840×2160 com o Óleo Real de 5000 px caiu de 3225 ms
  para 1751 ms (`--bench sweep_oil_real`), com os mesmos bytes. **Ainda trava**: sobram 41 carimbos
  de folha inteira, ~43 ms cada, e o tempo agora é a conta de pigmento por pixel (voltar da mistura
  para cor é ~43% do traço). O que foi medido e não resolve: mais threads (12 → 16 ou 23: −12%),
  cache de cores maior (256 → 4096 entradas: −6%; 65536: −16%). **Tentativa recusada em
  2026-12-18: espaçar mais os carimbos do dedo no tamanho gigante.** Com
  `kSmudgeMaxStepDiameterRatio` 0,025 → 0,05 o traço cai para 957 ms (25 carimbos) e → 0,1 para
  699 ms (17 carimbos), mas a pintura piora à vista: o mesmo traço pintado com os três valores e
  comparado lado a lado mostra cópias-fantasma das formas de borda dura (no dedo comum de 5000 px,
  degraus nítidos já em 0,05; no Óleo Real, o fantasma de um retângulo em 0,05 e de todas as formas
  em 0,1; diferença média de 7 a 20 níveis por canal contra o resultado de hoje). O passo de hoje
  já mostra faixas leves no dedo comum de 5000 px: não há folga para alargar. Não foi aplicado.
  **Conta de pigmento por pixel, medida em 2026-12-18 e sem ganho barato**: contador de ciclos
  temporário no laço de `StampTile_SmudgeMix` (com o custo do próprio contador, ~15 ciclos por
  trecho): voltar da mistura para cor 28%, forma da ponta e textura 20%, cache de codificação 14%,
  amostra do patch 12%, arredondar 11%, misturar 8%, dither 8%. Não há um desperdício só. Três
  tentativas com os mesmos bytes, todas desfeitas: (1) 16 threads no trabalho gigante em vez de
  12: 1724 ms contra 1742 ms, nada; (2) `DecodeMix` em linha no laço (sem a chamada por pixel):
  1782 ms contra 1742 ms, nada; (3) `EncodeMemo` maior: 4096 entradas 1707 ms, 16384 entradas
  1587 ms (−9%), mas o Óleo Real de 400 px piora de 31–32 para 35–38 ms e o dedo pigmento de
  39–42 para 45–51 ms (`oil_real`, `smudge_pigment`). Caminho que sobra para a velocidade: fazer a
  volta para cor em 4 pixels por vez em SSE2 com a mesma ordem de contas (laço delicado, ganho
  estimado e não medido de até ~14% do traço).
  **2026-12-18, segunda parte feita: a tela acompanha o traço pesado** (ver `done.md`, "Traço
  pesado: a tela acompanha"). O traço não ficou mais rápido; a janela deixou de ficar parada até o
  fim dele. Teste `HeavyStrokePresent`, janela 1280×720, eventos entregues em fila: Óleo Real de
  5000 px em 3840×2160, maior intervalo sem repintura de 1814–1917 ms (o traço inteiro) para
  74–87 ms; Óleo Real de 600 px com 80 eventos acumulados, de 1512–1663 ms para 37–39 ms. Mesmos
  bytes, mesma ordem dos pontos, do desfazer e dos ganchos da sala.
  **2026-12-18, terceira parte feita: fila de eventos da caneta** (pedido do usuário; ver `done.md`,
  "Traço pesado: a fila"). Com o motor atrasado, os movimentos e o soltar que chegam do sistema
  ficam guardados e são pintados em fatias de 12 ms; a janela atende o laço de eventos entre as
  fatias, e qualquer outra entrada esvazia a fila antes de ser atendida. Teste `StrokeQueueUi`: no
  Óleo Real de 5000 px os 10 eventos voltam em 43–48 ms (antes prendiam a janela por 2370–2425 ms)
  e o traço fica pronto em 2338–2551 ms; no de 600 px com 80 eventos, voltam em 14–31 ms (antes
  1649–1880 ms). Mesmos bytes, mesma ordem.
  **O que ainda falta:**
  - *O alvo de 50 ms não foi atingido no pincel de 5000 px*: o intervalo entre repinturas é um
    carimbo de folha inteira (43–75 ms) mais a repintura (~10 ms). Só cai mostrando o carimbo pela
    metade (repintar entre lotes de ladrilhos de um mesmo carimbo) ou acelerando o carimbo.
  - *A menor fatia da fila é um evento da caneta*: um evento que sozinho solta vários carimbos
    gigantes (mouse lento, 8 eventos para a folha inteira) ainda segura o laço de eventos por
    ~270 ms; a tela segue repintando no meio dele. Para fatiar dentro do evento o motor teria de
    guardar os carimbos pendentes e continuar depois (estabilizador, airbrush e subpassos do dedo
    dependem do estado do carimbo anterior).
  - *Caminho da mesa digitalizadora sem teste automático*: a fila trata `QTabletEvent` igual ao
    mouse (guarda uma cópia e reentrega), mas o teste só injeta eventos de mouse do sistema.
    Conferir com a mesa de verdade.
  - *Forma automática com pincel pesado pinta o traço duas vezes*: o redesenho da forma agora
    aparece na tela enquanto é pintado (antes eram 10,8 s parados numa folha 9999×9999), mas
    dobra a espera e a janela não atende entrada enquanto ele dura. Decidir: fatiar o redesenho
    pela fila, ou não oferecer a forma quando o traço à mão já custou segundos.
  - *O anel do cursor* já fica na caneta enquanto há fila, mas só é repintado entre dois itens:
    com carimbos de 100 ms ou mais ele anda no ritmo dos carimbos. Saída barata a decidir: mostrar
    o cursor do sistema (uma cruz, movida pelo compositor) enquanto a fila estiver atrasada.
  - *O aviso da forma automática* ("solte para aplicar") pode aparecer atrasado enquanto há fila.
  - *Em sala do Draw Coop a fila não se forma* (a ordem com a rede não foi estudada), e no
    anfitrião o traço pesado de um convidado é refeito fora do canvas (`net/coop_authority.cpp`),
    sem repintura no meio: a janela do anfitrião ainda para.
  - *Pincelada em segundo plano*: **prova de conceito feita** (2026-12-18, ver `done.md`),
    desligada de fábrica (caixa experimental em Preferências → Teclas e caneta, ou
    `DRAW_STROKE_WORKER=1`). Silhueta só quando o cálculo demora (traço curto não a mostra),
    tinta exata entrando aos poucos, traços encadeados, zoom e vista livres, autosave só com o
    canvas parado; mesmos bytes. O resultado e
    o histórico dividem os ladrilhos finais com a grade viva (cópia na escrita), sem cópia a mais
    por ladrilho tocado. Falta para
    sair de prova: conferir com a mesa de verdade (a última regra de espera só passou por teste
    automático); proteger as operações de camada que não usam transação; teto de memória com
    volta para o caminho de sempre;
    cancelar; forma automática, simetria, máscara, régua e sala; recortar a silhueta na folha;
    passar um verificador de corrida de threads.
- [ ] **Óleo Real médio: a absorção é o gargalo** (medido em 2026-12-18, `--bench
  sweep_oil_real_mid`: 600 px, 3840×2160, 60 eventos, 329 carimbos de 2,4 ms). 60% do traço é
  `SmudgeMixPatch::Update` (absorver a tinta sob a ponta) e 39% é pintar; no pincel de 5000 px a
  proporção se inverte (29% e 70%). A absorção rende 4,5× com 12 núcleos (a pintura, 9,6×): por
  carimbo ela mexe em ~64 MB (patch de 28 bytes por célula mais o cache por posição) e as threads
  disputam memória. **Feito:** divisão dinâmica das linhas entre as threads (ver `done.md`), −9 a
  −12% no traço. **Sem ganho, medido:** não atualizar os cantos do patch que a ponta nunca
  amostra (−4%), threads em espera ativa. **O que sobra** exige mexer em menos dados por carimbo
  e muda pixels (absorver em resolução menor acima de certo tamanho de ponta): só com comparação
  visual e goldens regenerados com auditoria. O laço do dedo comum (`smudge_source.cpp`) ainda
  usa fatias fixas e não foi medido.
  **Medido em 2026-12-19 (o fundo do cenário e o cache por posição):** o cenário rápido enchia cada
  ladrilho com uma cor chapada, e isso fazia o cache de codificação por posição acertar quase 100%.
  Dois fundos texturizados determinísticos (`sweep_oil_real_mid_tex`, paleta local pequena, e
  `..._mid_tex_hf`, cor quase única por pixel) custam **+3 a +5%** (mediana 602 → 618 e 619 ms): o
  número antigo era otimista em só ~20 ms. **E o cache por posição se paga:** desligá-lo
  (`kMaxEncodedCacheCells = 0`, byte-idêntico por construção, medido e revertido) dá **681 ms** no
  chapado (+13%), **893 ms** no liso (+44%) e **905 ms** no granulado (+46%) — sem ele o custo do
  traço passa a depender da paleta da arte. Logo, encolher o estado do patch não pode vir de jogar
  fora os 28 B por célula: sobra quantizar as bandas (24 → 12 B, `int16`), o que muda pixels e pede
  auditoria de golden.
  **Quantização `int16` das bandas: medida e recusada (2026-12-19).** Feita atrás de macro
  (`DRAW_SMUDGE_BAND_INT16`, build próprio, medido e revertido): 48 → 32 B por célula e o patch de
  600 px de 34,9 → 23,3 MB, com erro de ±1 no canal. **Custo:** +12% no chapado (mediana 685 contra
  613 ms em 5 rodadas intercaladas) e +14% no granulado (719 contra 630); `perf stat` mostra +17% de
  instruções (96,8 contra 82,4 G), quase tudo nas conversões `uint16`→`float` por célula. A
  hipótese do L3 também não fechava: `cells_` sozinho já tem 20 MB, então o patch nunca cabia nos
  32 MB do CCD de qualquer jeito, e o ganho de bytes não paga a aritmética. **Auditoria de pixel**
  (dumps `--dump-canvas` + `Program/scripts/compare_canvas.py`): 0,19% dos canais e 0,75–0,78% dos
  pixels mudam, sempre ±1, alfa intacto. Descartada: o traço fica mais lento *e* deixa de ser
  byte a byte. O que resta para o estado do patch é layout (separar chaves de valores), não
  precisão.
- [ ] **Mistura de cor**: o dedo pigmento ainda custa ~1,8× o Normal. Próximo: `DecodeMix` em lote
  (SIMD), bit a bit. **Tentativa recusada em 2026-12-09**: memo exato de `DecodeMix` teve ~28% de
  acerto, e o custo de montar a chave comeu o ganho.
- [ ] **Dedo gigante lento**: a memória foi resolvida, mas um traço curto de 5000 px levava 7–40 s na
  última medição. **2026-12-18, primeira parte feita** (ver `done.md`, "Óleo gigante: a leitura fora
  da folha"): riscar de ponta a ponta uma folha 3840×2160 com o Óleo Real de 5000 px caiu de 3225 ms
  para 1751 ms (`--bench sweep_oil_real`), com os mesmos bytes. **Ainda trava**: sobram 41 carimbos
  de folha inteira, ~43 ms cada, e o tempo agora é a conta de pigmento por pixel (voltar da mistura
  para cor é ~43% do traço). O que foi medido e não resolve: mais threads (12 → 16 ou 23: −12%),
  cache de cores maior (256 → 4096 entradas: −6%; 65536: −16%). **Tentativa recusada em
  2026-12-18: espaçar mais os carimbos do dedo no tamanho gigante.** Com
  `kSmudgeMaxStepDiameterRatio` 0,025 → 0,05 o traço cai para 957 ms (25 carimbos) e → 0,1 para
  699 ms (17 carimbos), mas a pintura piora à vista: o mesmo traço pintado com os três valores e
  comparado lado a lado mostra cópias-fantasma das formas de borda dura (no dedo comum de 5000 px,
  degraus nítidos já em 0,05; no Óleo Real, o fantasma de um retângulo em 0,05 e de todas as formas
  em 0,1; diferença média de 7 a 20 níveis por canal contra o resultado de hoje). O passo de hoje
  já mostra faixas leves no dedo comum de 5000 px: não há folga para alargar. Não foi aplicado.
  **Conta de pigmento por pixel, medida em 2026-12-18 e sem ganho barato**: contador de ciclos
  temporário no laço de `StampTile_SmudgeMix` (com o custo do próprio contador, ~15 ciclos por
  trecho): voltar da mistura para cor 28%, forma da ponta e textura 20%, cache de codificação 14%,
  amostra do patch 12%, arredondar 11%, misturar 8%, dither 8%. Não há um desperdício só. Três
  tentativas com os mesmos bytes, todas desfeitas: (1) 16 threads no trabalho gigante em vez de
  12: 1724 ms contra 1742 ms, nada; (2) `DecodeMix` em linha no laço (sem a chamada por pixel):
  1782 ms contra 1742 ms, nada; (3) `EncodeMemo` maior: 4096 entradas 1707 ms, 16384 entradas
  1587 ms (−9%), mas o Óleo Real de 400 px piora de 31–32 para 35–38 ms e o dedo pigmento de
  39–42 para 45–51 ms (`oil_real`, `smudge_pigment`). Caminho que sobra para a velocidade: fazer a
  volta para cor em 4 pixels por vez em SSE2 com a mesma ordem de contas (laço delicado, ganho
  estimado e não medido de até ~14% do traço).
  **2026-12-18, segunda parte feita: a tela acompanha o traço pesado** (ver `done.md`, "Traço
  pesado: a tela acompanha"). O traço não ficou mais rápido; a janela deixou de ficar parada até o
  fim dele. Teste `HeavyStrokePresent`, janela 1280×720, eventos entregues em fila: Óleo Real de
  5000 px em 3840×2160, maior intervalo sem repintura de 1814–1917 ms (o traço inteiro) para
  74–87 ms; Óleo Real de 600 px com 80 eventos acumulados, de 1512–1663 ms para 37–39 ms. Mesmos
  bytes, mesma ordem dos pontos, do desfazer e dos ganchos da sala.
  **2026-12-18, terceira parte feita: fila de eventos da caneta** (pedido do usuário; ver `done.md`,
  "Traço pesado: a fila"). Com o motor atrasado, os movimentos e o soltar que chegam do sistema
  ficam guardados e são pintados em fatias de 12 ms; a janela atende o laço de eventos entre as
  fatias, e qualquer outra entrada esvazia a fila antes de ser atendida. Teste `StrokeQueueUi`: no
  Óleo Real de 5000 px os 10 eventos voltam em 43–48 ms (antes prendiam a janela por 2370–2425 ms)
  e o traço fica pronto em 2338–2551 ms; no de 600 px com 80 eventos, voltam em 14–31 ms (antes
  1649–1880 ms). Mesmos bytes, mesma ordem.
  **O que ainda falta:**
  - *O alvo de 50 ms não foi atingido no pincel de 5000 px*: o intervalo entre repinturas é um
    carimbo de folha inteira (43–75 ms) mais a repintura (~10 ms). Só cai mostrando o carimbo pela
    metade (repintar entre lotes de ladrilhos de um mesmo carimbo) ou acelerando o carimbo.
  - *A menor fatia da fila é um evento da caneta*: um evento que sozinho solta vários carimbos
    gigantes (mouse lento, 8 eventos para a folha inteira) ainda segura o laço de eventos por
    ~270 ms; a tela segue repintando no meio dele. Para fatiar dentro do evento o motor teria de
    guardar os carimbos pendentes e continuar depois (estabilizador, airbrush e subpassos do dedo
    dependem do estado do carimbo anterior).
  - *Caminho da mesa digitalizadora sem teste automático*: a fila trata `QTabletEvent` igual ao
    mouse (guarda uma cópia e reentrega), mas o teste só injeta eventos de mouse do sistema.
    Conferir com a mesa de verdade.
  - *Forma automática com pincel pesado pinta o traço duas vezes*: o redesenho da forma agora
    aparece na tela enquanto é pintado (antes eram 10,8 s parados numa folha 9999×9999), mas
    dobra a espera e a janela não atende entrada enquanto ele dura. Decidir: fatiar o redesenho
    pela fila, ou não oferecer a forma quando o traço à mão já custou segundos.
  - *O anel do cursor* já fica na caneta enquanto há fila, mas só é repintado entre dois itens:
    com carimbos de 100 ms ou mais ele anda no ritmo dos carimbos. Saída barata a decidir: mostrar
    o cursor do sistema (uma cruz, movida pelo compositor) enquanto a fila estiver atrasada.
  - *O aviso da forma automática* ("solte para aplicar") pode aparecer atrasado enquanto há fila.
  - *Em sala do Draw Coop a fila não se forma* (a ordem com a rede não foi estudada), e no
    anfitrião o traço pesado de um convidado é refeito fora do canvas (`net/coop_authority.cpp`),
    sem repintura no meio: a janela do anfitrião ainda para.
  - *Pincelada em segundo plano*: **prova de conceito feita** (2026-12-18, ver `done.md`),
    desligada de fábrica (caixa experimental em Preferências → Teclas e caneta, ou
    `DRAW_STROKE_WORKER=1`). Silhueta só quando o cálculo demora (traço curto não a mostra),
    tinta exata entrando aos poucos, traços encadeados, zoom e vista livres, autosave só com o
    canvas parado; mesmos bytes. O resultado e
    o histórico dividem os ladrilhos finais com a grade viva (cópia na escrita). Falta para sair
    de prova: conferir com a mesa de verdade e
    decidir se a silhueta serve para pintar; teto de memória com volta para o caminho de sempre;
    cancelar; forma automática, simetria, máscara, régua e sala; recortar a silhueta na folha;
    passar um verificador de corrida de threads.

### Desempenho e testes: o que sobra das rodadas de dezembro

As medições e o que foi feito (linha de base, as três rodadas do pincel gigante, a suíte em
conjuntos) estão em [`done.md`](done.md), seção "Desempenho e testes (dezembro de 2026)".

- [ ] **Borda esfumada, resto**: sobra por pixel uma divisão, a consulta da queda radial e o hash
  do dither, todos escalares. Candidato: dois pixels por vez (mesmos bytes, laço bem mais
  delicado) ou ponto fixo (muda pixels: classe 4, goldens com auditoria). Medir antes onde está o
  tempo: o perfil desta rodada é anterior ao SSE2.
- [ ] **Alocação de ladrilho**: 256 KB via `aligned_alloc` + `memset` a cada ladrilho novo.
  Candidato: reserva de ladrilhos reaproveitados.
- [ ] O ramo `!from_suspended` (a retomada chega antes de o Host notar a queda) não tem teste que
  o force: no Linux ele não acontece sozinho, no Windows acontecia por acaso neste teste.
- [ ] **Banda de memória**: cada ladrilho lê a camada ativa e a base e grava a superfície, 256 KB
  cada. Candidatos: compor linha a linha direto na superfície (sem o acumulador de 256 KB) e
  pular a mistura quando o ladrilho só tem a camada ativa. Medir com `perf` (precisa de
  `sudo sysctl kernel.perf_event_paranoid=1`) antes de escolher.
- [ ] **Primeira montagem da base**: 1,6 ms por ladrilho com 11 camadas embaixo. Só pesa no
  primeiro traço sobre uma área ainda não composta.

### Revisão de otimização (2026-12-11, código conferido)

Candidatos que não estão nas sub-fases acima. Nenhum número aqui é ganho: são pontos a medir, com a
regra de sempre (antes/depois, mesma máquina, mesmos pixels). Os três primeiros são o mesmo problema
da F40 visto pelo lado do desempenho.

- [ ] **Gravar um pincel recomprime todos os pincéis.** `SaveBrushStore` percorre todos os presets e
  `SaveOneBrush` monta `BrushFileBytes` (zlib de todas as máscaras) antes de comparar com o arquivo
  (`io/brush_store.cpp:114-129, 200-212`). Com 400 pincéis, criar/editar/excluir um paga O(N)
  compressões. Candidato: marca de "sujo" no gerenciador (ou índice com mtime + hash) e comprimir só
  o alterado; comparar primeiro um metadado leve. Gate: mudar 1 de 400 → só 1 arquivo recomprimido;
  gravação medida antes/depois; `BrushStore` bit a bit sem mudar.
  *Conferido em 2026-12-21:* dentro de uma sessão isso **já não acontece** — `BrushStampCache`
  (`io/brush_store.cpp:178-246`) guarda hash de conteúdo + tamanho + mtime e `SaveOneBrush` sai antes
  de montar os bytes quando bate. O que sobra é a **abertura a frio**, com o cache vazio; é isso que
  um índice persistente (F40a) resolve.
- [ ] **Abrir o app decompõe todas as máscaras.** `BrushManager()` → `LoadBrushStore` →
  `LoadOneBrush` descomprime ponta, quadros e textura de todos os pincéis (`brush_manager.cpp:58-61`,
  `io/brush_store.cpp:225-249`, `io/brush_file.cpp:150-237`). Candidato: índice leve + carga sob
  demanda (F40a). Gate: tempo de abertura e pico de RSS com 400 pincéis antes/depois; pincel
  selecionado pinta igual (hash).
- [ ] **A paleta reconstrói tudo a cada mudança** (parcial em 2026-12-12). `BuildToolGrid` recria
  um widget por pincel (`ui/brush/brush_palette_grid.cpp`). **Feito:** a miniatura da ponta fica em
  cache por ponta (`CachedTipThumb` em `ui/brush/brush_preset_icon.cpp`; `BrushTip` é imutável e o
  `weak_ptr` invalida a entrada quando a ponta é liberada): 300 ícones com ponta de 512 px,
  38 ms → 1,3 ms (lib em Debug). A busca e a tag são normalizadas uma vez por montagem
  (`MakeBrushPresetFilter`): 300 presets, 0,33 → 0,26 ms. Digitar na busca ou trocar a tag não
  remonta mais a lista de tags (`RebuildGridCells`). **Falta:** atualizar só a célula alterada em
  vez de recriar todas, e a grade virtualizada na F40c. Gate: 400 pincéis, reconstrução medida
  antes/depois; teste de UI por evento; nenhum pixel muda.
- [ ] **Um carimbo, três vetores no heap — medido e recusado (2026-12-21).** `StampOne` alocava
  `modified_tiles` e copiava o vetor devolvido por `StampBatch`, que por sua vez alocava
  `modified_tiles` e `modified_flags`. Implementado com scratch reutilizável em `BrushEngine`,
  fazendo `StampBatch`/`StampMixBatch`/`StampSequentialBatch` acrescentarem os ladrilhos na mesma
  ordem: **bytes idênticos** (GoldenReplay, `BrushStrokeEngine`/`LargeDabGolden` e
  `BrushEditorEngine` verdes, sem regenerar). Medido em Release, 8 pares intercalados, cenário novo
  `--bench tiny` (512×512, 1 camada, 2000 dabs de 1 px): primeira rodada 3,23 → 2,94 ms (mediana,
  −9%, 8/8 pares); segunda rodada, mesma máquina e mesmos binários, 3,26 → 3,25 ms (−0,3%, 4/8
  pares). Em `--bench small` (60 dabs de 60 px), 12,84 → 12,71 ms (−1%, ruído). Como o ganho não
  se reproduziu, o diff do motor foi revertido; ficou o cenário `tiny` como sonda barata. Se o
  assunto voltar: medir **contagem de alocações** (não só tempo) e olhar `bands`/`owner`/
  `band_modified` dos modos de mistura, que alocam por lote.
- [ ] **Carga de tinta a 64 px** (já no `done.md`): o custo está em `ApplyMixPixel`/
  `StampTile_SmudgeMix` e no `LoadCell` por célula do patch. Candidatos a medir, bit a bit:
  `DecodeMix` em lote/SIMD (ver a pendência "Mistura de cor"); `EncodeMemo` de 256 para 512/1024
  entradas só se a taxa de acerto subir; preencher a célula de carga pronta e copiar quando
  `load.amount == 1`. Gate: `--bench carry_ink` 64/200/600 e os hashes de
  `BrushEditorEngine`/`Bristles` sem regenerar.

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
