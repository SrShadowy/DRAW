# Detalhes do que falta

> A lista do que fazer está no [`ROADMAP.md`](ROADMAP.md). Aqui fica o que é preciso ler **antes de começar**
> um item: contrato, decisões do usuário, limites declarados, gate de saída e o que já foi medido.
> O que já foi entregue está em [`done.md`](done.md).
>
> Quando um item ficar pronto: tirar do ROADMAP, apagar a parte dele daqui e registrar em `done.md`.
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

## F22 — Liquify suave em várias camadas [F22a–F22d entregues em 2026-12-17; faltam o Wine e a F22e]

Pedido do usuário em 2026-12-09 ("Smooth multi-layer liquify"): deformar o desenho com um pincel,
sem serrilhar nem borrar a cada passada, movendo **várias camadas juntas** para linha, cor e sombra
continuarem alinhadas. Independe da F21. Motor (F22a), ferramenta (F22b), várias camadas (F22c) e
coop (F22d) entregues em 2026-12-17, com as medições: ver [`done.md`](done.md), "F22".

### Contrato de qualidade ("suave")

- As pinceladas acumulam um **campo de deslocamento**; os pixels saem sempre do **original**, com uma
  única reamostragem. Passar dez vezes não pode borrar dez vezes.
- O mesmo campo vale para todas as camadas escolhidas.
- Interpolação com alfa pré-multiplicado (I9: armazenamento continua straight), sem halo nas bordas.

### O que falta

- [ ] **F22e — Sessão longa na sala (se fizer falta).** Para o liquify da sala voltar a reamostrar
  sempre do original entre gestos: pausar a conferência de `LAYER_CHECKSUM` das camadas da sessão
  nas duas pontas e, no anfitrião, não deixar a prévia entrar em snapshot nem em commit de outro
  participante. Mexe em `draw_net`; não foi pedido.
- [ ] Mesmo gesto = mesmos pixels, no Linux e no Wine. No Linux, fixado por hash (`Liquify` [13]);
  **no Wine ainda não rodou** (a suíte do Wine fica para a build de release).
- **Meta de fluidez aceita pelo usuário (2026-12-29):** até 8 ms por evento no núcleo em 12
  camadas com pincel de 500 px (medido em 2026-12-17: 6,57 ms, pior 9,94). Falta medir o evento
  inteiro na janela (compor e pintar a tela).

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
- Um caco dos Cristais tem no mínimo 12 px (três células da malha): em pincel pequeno saem poucos.
- As opções do liquify (modo, força, dureza, distorção, inércia, pressão) não são gravadas: voltam ao padrão ao abrir o
  programa. O tamanho é gravado, como o dos pincéis.
- A malha do campo tem 4 px: pincel menor que 8 px não existe, e o anel do cursor mostra o tamanho
  do slider mesmo abaixo disso.
- Guia, régua e simetria do traço não valem para o liquify.

### Decisões em aberto

Nenhuma. Respondidas pelo usuário em 2026-12-17: camadas Linework **ficam de fora** e as camadas
são escolhidas **por pasta e por seleção múltipla, as duas**; em 2026-12-29: a meta de fluidez de
8 ms por evento está boa.

---

## F24–F34 — Recursos de conforto e paridade [restam F25, F32 e F33]

Escopo aceito pelo usuário em 2026-12-09. Não há dependência obrigatória entre elas. Detalhar
sub-fases e gate de saída antes de começar cada uma. Pesos medidos no código em 2026-12-09
(P < M < G): F25 M/G, F32 G; F33 é só uma ideia para o futuro.

Já entregues (ver [`done.md`](done.md)): F54 (formas), F55 (presets de degradê), F24 (PSD, abrir e salvar), F27 (simetria, pela F41e), F31
(réguas de perspectiva, pela F41c) e F34 (organizar pincéis e favoritos, F34a–F34f). O que sobrou
da F24 e da F34 está nas pendências, no fim deste arquivo.

| Fase | Recurso | O que entrega | Cuidado |
|---|---|---|---|
| [ ] F25 | **Máscara de camada** (segunda versão entregue; ver abaixo) | Esconder e revelar sem apagar pixels | Um compositor só (I6); desfazer (I2), `.draw` versionado (I10), coop |
| [ ] F32 | **Camadas de ajuste** | Matiz/saturação, brilho e curvas sem alterar os pixels | Mexe no compositor: medir antes e depois; `.draw` versionado (I10) |
| [ ] F33 | **Timelapse** — *opcional, menor prioridade* | Gravar o processo do desenho | A pessoa já pode gravar a tela. Não descartado; só depois de todas as outras |

F32 e F33 não começaram (conferido no código em 2026-12-12): não há camada de ajuste nem timelapse.

### F25 — Máscara de camada [EM ANDAMENTO — segunda versão em 2026-12-22]

> **Avaliação do usuário (2026-12-13): a máscara está em estado inicial e ainda vai precisar de
> muita edição para ficar boa.** A primeira versão abaixo é ponto de partida, não frente
> encerrada: não tratar a F25 como concluída nem construir sobre ela como se estivesse pronta. O
> que falta ainda não foi listado pelo usuário; os "Limites declarados" abaixo são o mínimo
> conhecido, não a lista completa.

O que a primeira versão entregou (compositor, núcleo, histórico, motor, painel, correções e
testes) está em [`done.md`](done.md), "F25".

**Decisões do usuário que seguem valendo:**
1. (2026-12-12) **A máscara guarda quanto esconde** (alfa 0 = nada, 255 = tudo; sem ladrilho = tudo
   à mostra). Quebra de contrato aprovada (classe 4); o layout do `.draw` não mudou
   (`DRAW_VERSION` segue 1).
2. (2026-12-15) **Vale o valor da cor, como no Photoshop:** preto esconde, branco revela e cinza
   deixa meio à mostra. A borracha e a cor transparente revelam; dedo e desfoque agem sobre o que
   já está na máscara.

3. (2026-12-22) **A máscara tem de ser visível, dar para ocultar, unir à camada e desativar.**
   Entregue: ver "F25" em [`done.md`](done.md), "Segunda versão".

**O que falta** (limites conhecidos; a segunda versão foi testada à mão em 2026-12-24):
- Na sala do Draw Coop a máscara vale desde 2026-12-22 (protocolo 11, ver [`done.md`](done.md)) e
  foi testada à mão em 2026-12-29: criar, pintar, conferir dos dois lados e desfazer.
- Ctrl+T em uma camada só: a prévia aplica a máscara dela (2026-12-24), mas não a da pasta em volta.
- Linework (máscara desde 2026-12-30, ver `done.md`): não há "Aplicar", porque os pixels saem dos
  traços. Na sala, mover ou transformar leva a máscara, mas o Ctrl+Z de lá só devolve a máscara: a
  edição de traços ainda não se desfaz na sala (F14).
- `.sai2` continua sem máscara (aviso ao salvar). Um build antigo que abra um `.draw` novo mostra a
  máscara desativada como ativa.
- Fita (ribbon) na máscara segue acumulando como preto.

---

## F36 — Atalhos de conforto pedidos pelo vakim [EM ANDAMENTO — código entregue; faltam as conferências abaixo]

Pedido do vakim em 2026-12-10, repassado pelo usuário. Só interface: não muda o motor de pincel
(I8) nem o formato de arquivo. F36a (setas movem o que está sendo movido ou transformado), F36b
(`[`/`]` no registry) e F36c (Ctrl+Alt + arrastar ajusta tamanho e densidade) entregues em
2026-12-12: ver [`done.md`](done.md), "F36".

**Falta conferir:**
- [ ] **F36b:** conferir `[`/`]` no Wine. No teclado ABNT2, testado em 2026-12-24.
- [ ] **F36c:** testar no Windows/Wine. No KDE/Wayland, testado em 2026-12-24.

**Limites declarados:** Ctrl+Alt é **fixo** (a tabela de modificadoras da F48 guarda uma tecla por
função e não expressa combinação); no Windows o AltGr chega como Ctrl+Alt e também ajusta o
pincel; só vale com ferramenta de pincel e fora da transformação. Na F36a o escopo saiu diferente
do planejado: com Mover a seta desloca a camada mesmo sem seleção, e com ferramenta de seleção
desloca só o contorno (ficha `agents/12`).

---

## Alternativa adiada — nó de transformação não destrutivo (escopo para revisão)

A F39 (mover e transformar grupo e várias camadas, caminho A) foi entregue: ver
[`done.md`](done.md), "F39". Esta seção é a opção C, que ficou adiada.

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

## F40 — Biblioteca de pincéis, texturas, paletas e referências [ENTREGUE em 2026-12-29]

Pedido do usuário em 2026-12-11: "Pincéis, paletas, texturas, referências — a galera tem 400 brushes
e não acha nenhum. Quer biblioteca, tags, preview." Peso G. Só interface e armazenamento de
preferências: não muda pixels (I8), não entra no desfazer (I2) nem no coop.

Objetivo: uma biblioteca única de recursos de pintura — pincéis, texturas, paletas e imagens de
referência — com busca, tags, favoritos e prévia, que continue rápida com centenas de itens.

**Já entregue** (ver [`done.md`](done.md), "F40" e "F34"): tópico (`tool_category`) e tags no
preset, busca por nome/tag e filtro por tag na paleta (2026-12-12); arrastar para outra
sub-ferramenta, ícone, favoritos na barra e nome inteiro (F34). O ponto de partida abaixo é
anterior a essas entregas; o que ele diz sobre carga e reconstrução da grade continua valendo.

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
- [x] **F40d — Texturas e paletas na mesma biblioteca.** Textura compartilhada com nome, tags,
  miniatura e id estável, referenciada pelo pincel (o `.drawbrush` pode embutir uma cópia se o id
  sumir, como hoje); paletas nomeadas (criar, renomear, importar, exportar, tags), mantendo as cores
  recentes da F30. O seletor de cor em si (formatos de roda) é a F43. Tudo em
  preferências/configuração; o documento não muda.
- [x] **F40e — Referências.** Biblioteca de imagens de referência com nome, tags e miniatura, várias
  abertas ao mesmo tempo (o board é a F41a); arrastar da biblioteca para o board ou para o canvas.
  Decidir se guarda só o caminho ou uma cópia; no primeiro caso, caminho sumido mostra a miniatura e
  um aviso.
- [x] **F40f — Importar/exportar a biblioteca.** O pacote `.drawbrushes` da F21i leva os pincéis;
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

**Decisões** (1 e 2 resolvidas na F40a: sem índice, e a carga adiada mora no `BrushTip`; 3 e 4
resolvidas na F40d–F40f):
3. Pacote da biblioteca: formato irmão `.drawassets` (pincéis + texturas + paletas, fluxo zlib
   único com os mesmos tetos), mantendo `.drawbrushes` compatível (decidido em 2026-12-29).
4. Referência: guarda o caminho + miniatura; caminho sumido mostra a miniatura e um aviso (decidido
   em 2026-12-29).

---

## F41 — Referência integrada: board, conta-gotas, guias e simetria [EM ANDAMENTO — faltam board, conta-gotas, régua curva, replay da simetria e F41g]

Pedido do usuário em 2026-12-11: "Referência integrada. Board de referências, conta-gotas de imagem,
grade de perspectiva, régua, simetria — sem sair do app." Peso M/G. Reaproveita a janela de
referência da F29 e absorveu F27 (simetria) e F31 (réguas de perspectiva). Guias e board são
apresentação (I7); simetria e encaixe mudam pixels e precisam ser determinísticos (I8).

**Já entregue** (ver [`done.md`](done.md), "F41"): perspectiva de 1, 2 e 3 pontos (F41c), régua reta
e régua livre (parte da F41d) e simetria local com espelho livre (F41e), em 2026-12-12; simetria na
sala do Draw Coop (parte da F41f, protocolo 9), em 2026-12-17; réguas nas bordas,
linhas-guia e margens da folha (F41h e F41i), em 2026-12-30.

**Ponto de partida do que falta** (conferido no código em 2026-12-11):
- `reference_window` (F29) abre **uma** `QImage`, com zoom, giro e conta-gotas
  (`SetPickMode`/`PickColorAt` emitem `colorPicked`); não há board, abas nem várias imagens.
- O conta-gotas do canvas (`canvas_pointer_handler.cpp`) e o da referência são caminhos separados;
  Alt no canvas pega do documento, nunca da referência.
- O board pode reaproveitar a biblioteca de referências da F40e (id, tags, miniatura).

**Sub-fases:**
- [ ] **F41a — Board de referências.** Várias imagens numa janela só (miniaturas/abas, arrastar
  para reordenar, fechar), cada uma com zoom e giro próprios, e escolher uma imagem para o
  conta-gotas. A F60 já entregou várias imagens, arrastar arquivos para dentro e pegar cor. O quadro fica
  guardado entre aberturas desde 2026-12-24 (`<AppData>/references/`), nunca no `.draw`.
- [ ] **F41d — Régua (restam elipse/círculo e curva).** O traço segue a guia como se fosse uma
  máscara, sem mudar o motor; encaixe antes de `StrokePoint`. O estabilizador fica dentro do motor
  e puxa o traço em linha reta até o alvo, o que cortaria uma curva por dentro: a saída sem mexer
  no motor é gerar pontos densos ao longo do arco antes do `StrokePoint`, com o estabilizador
  desligado no traço. Falta também medir o custo do desenho das linhas de fuga durante o traço e
  testar no Windows/Wine e com mesa de verdade. Ainda é uma régua só por vez (ver F41g).
- [ ] **F41e — Simetria (resta o replay).** A gravação de replay guarda só o traço original: o
  replay precisa saber que o traço era simétrico (anda junto com a F41f). O custo por cópia com
  pincel grande não foi medido.
- [ ] **F41f — Coop e persistência (resta a persistência).** Simetria e encaixe já chegam iguais
  aos dois lados da sala; falta a gravação de replay levar as cópias. Guias e board são locais
  (não entram no `.draw`).
- [ ] **F41g — Várias réguas e linhas de simetria independentes** (registrada em 2026-12-12).
  Hoje há uma régua por vez (`StrokeGuide` guarda um par de pontos) e as linhas do espelho livre
  passam todas pelo mesmo centro, igualmente espaçadas (`SymmetrySettings`). Entrega: uma lista de
  réguas, cada uma com lugar e ângulo próprios (o traço encaixa na mais próxima de onde começa), e
  linhas de espelho soltas, cada uma com centro e ângulo próprios. Gate: com uma régua e uma linha
  o resultado é o de hoje (hash); apagar e reordenar não toca o documento nem o histórico; o custo
  por cópia segue a medição da F41e. Decidir antes: como duas linhas de espelho soltas se combinam
  (cada uma copia só o original, ou as cópias se copiam entre si).

**Limites declarados que continuam valendo:**
- *Linhas-guia e margens (F41h/F41i):* valem enquanto o documento está aberto e não vão no `.draw`; a régua
  conta em pixels. Na sala cada pessoa tem as suas, e quando o anfitrião muda o tamanho do canvas a partir do
  centro só as dele acompanham o desenho. Margem espelhada para página par e ímpar ficou para depois.
- *Guias (F41c/F41d):* a guia é configuração global do programa (decisão do usuário, 2026-12-29),
  não por documento: não entra no `.draw` (I7) e vale para os documentos abertos. Só traço de pincel encaixa;
  Linework, reta com Shift, balde e seleção não. O anel do cursor segue o ponteiro, não o ponto
  encaixado.
- *Simetria (F41e):* com cópias não há forma automática (F26) nem a reta com Shift é copiada; a
  ponta do pincel é girada, não espelhada como imagem (ponta assimétrica não sai refletida de
  verdade); variação de cor por traço e espalhamento são sorteados por cópia (a semente vem do
  primeiro ponto), então não saem idênticos entre as cópias; o centro volta ao meio da folha ao
  trocar de documento e não é salvo.
- *Simetria na sala (F41f):* o anfitrião pinta todas as cópias do traço de um convidado (até 16
  traços por gesto) e o tempo dele não foi medido; o seno e o cosseno do azimute da caneta
  inclinada são calculados nos dois lados e podem diferir no último bit entre Linux e Windows
  (aí o resultado oficial do anfitrião substitui a prévia ao soltar). Testada em sala de verdade pelos
  testadores (2026-12-29). Pintar na máscara vale na sala desde a F25 (2026-12-22). Todos na sala precisam da mesma versão (protocolo 11).

**Gate de saída:**
- Guia desligada = pixels de hoje, bit a bit (GoldenReplay sem regenerar); board e guias não mudam
  pixels, undo nem arquivo (I7).
- Simetria/encaixe ligados: mesmo evento = mesmos pixels no Linux e no Wine; um traço = um item de
  desfazer (I2/I3); nos dois lados do coop o canvas termina igual (I8).
- Board e conta-gotas sobrevivem a reiniciar; arquivo de referência sumido não trava o app.
- G3 = 0, G4 vazio, G5 vazio, G6 = 1, G7 sem crescimento; memória dentro do teto do topo.

**Decisões (respondidas pelo usuário em 2026-12-29):**
1. Guias: **preferência global do programa**, não por documento (sem entrar no `.draw`).
2. Simetria vale para seleção, transformação, balde e Linework? Proposta: só traço de pincel na
   primeira versão. *(em aberto)*
3. Régua curva: spline livre ou arcos/elipses apenas? Proposta: reta + elipse na primeira versão.
   *(em aberto)*
4. Board de referências: **janela própria** (como a F60/F29).

---

## F42 — Exportação sem drama [EM ANDAMENTO — restam PDF (F42c) e SVG (F42d)]

Pedido do usuário em 2026-12-11: "Exportação sem drama. PSD, PNG com transparência, PDF, SVG, e
'exportar camada por camada' que funcione." Peso G. Não muda o documento, o undo nem o coop: é só
leitura (snapshot quando preciso). PSD aproveita a F24.

**Já entregue** (ver [`done.md`](done.md), "F42"): PNG com transparência (F42a) e exportar camada
por camada (F42b); em 2026-12-24, o diálogo único, com prévia, tamanho, DPI, PSD, progresso e cancelar
(F42e e F42f). Limite declarado da F42b: no arquivo por camada, modo de mesclagem e recorte não saem.

**Ponto de partida do que falta:** não há PDF nem SVG. Formato novo entra em `ExportFormat` e em
`RunExportJob` (`io/export_job.cpp`), que já roda em segundo plano sobre um `ShareCanvasSnapshot`; o diálogo
esconde as opções que não valem para o formato (`ExportDialog::UpdateState`).

**Sub-fases** (nesta ordem):
- [ ] **F42c — PDF.** PDF raster (uma página por documento, ou uma por camada/página escolhida), com
  tamanho de página, margem e compressão Flate; escritor em C++ puro em `io/` (sem Qt, G3 = 0), com
  o documento lido por snapshot. Gate: abre em dois leitores, página e pixels conferidos; sem
  dependência nova no build Windows.
- [ ] **F42d — SVG.** Camadas Linework saem como `<path>` vetorial; camadas raster entram como
  `<image>` embutida (base64 PNG) ou ficam de fora, à escolha. Declarar que modos de mesclagem e
  texturas podem não bater em todos os visualizadores. Gate: abre no navegador e no Inkscape; traço
  vetorial comparado com o raster do app dentro da tolerância acordada.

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

## F43 — Seletor de cor: roda, quadrado, triângulo e elipse [ENTREGUE — testado à mão em 2026-12-24]

Pedido do usuário em 2026-12-12. Peso M. Só interface: não muda pixels (I8), não entra no desfazer
(I2) nem no coop. F43a–F43d (formato plugável, quadrado SV, triângulo e esfera cromática) e a cor
pelo teclado entregues em 2026-12-13: ver [`done.md`](done.md), "F43".


**Gate de saída:**
- A mesma cor (mesmo hex) escolhida em qualquer formato produz o mesmo `Color32` e o mesmo
  `colorChanged`; trocar de formato não altera a cor ativa nem o pincel.
- Sem regressão de pixels, undo ou coop; GoldenReplay sem regenerar.
- Teste de UI por eventos de mouse/teclado em duas larguras de painel; nenhum número/cor solto fora
  do tema; G7 sem crescimento.
- Preferência de formato sobrevive a reiniciar; `LayoutSnapshot` continua v1 (sem campo novo).

**Limites declarados:** o índice da aba aberta do painel é guardado no layout (v1); como a aba
Sliders deixou de existir, um layout ou perfil salvo antes pode abrir o painel numa aba vizinha na
primeira vez. O `ColorWheel` antigo (`ui/color/color_wheel.cpp/.hpp`, fora do CMake e sem
chamador) ficou como estava: remover é classe 4, só com pedido.

---

## F44 — Redimensionar o canvas atual [ENTREGUE]

Pedido do usuário em 2026-12-12: "redimensionar um novo tamanho de canvas para não precisar criar
um novo e sim mudar a resolução do atual". Peso M/G. Muda dimensões do documento e pixels visíveis:
entra no desfazer (I2) e, no coop, precisa de mensagem própria (I8).

Motor (F44a), desfazer num passo (F44b) e a ação **Imagem → Tamanho do Canvas...** entregues em
2026-12-12: ver [`done.md`](done.md), "F44".

**Falta:**
- [ ] **Extras da sala, se fizerem falta:** desfazer o redimensionamento e recortar o canvas em sala.

**Gate de saída do que falta:** nos dois lados do
coop o canvas termina igual; GoldenReplay sem regenerar; G1/G1c/G2/G3/G3b/G4 vazios, G5 vazio,
G6 = 1, G7 sem crescimento.

**Decisões de 2026-12-12 que seguem valendo:**
1. "Redimensionar" é só **tamanho do canvas** (cresce/diminui sem reamostrar o desenho). Escala de
   imagem fica para uma F44e futura, se pedida.
2. Âncoras: canto superior esquerdo e centro. Grade de 9 posições fica para depois.
3. Encolher descarta em definitivo o que fica fora, com aviso no diálogo (o raster é recortado no
   pixel, não só o ladrilho inteiro).
4. O DPI muda junto, sem efeito nos pixels.
5. A seleção de pixels acompanha o deslocamento e é recortada aos novos limites.

**Limite declarado da Linework:** o modelo vetorial preserva nós fora do canvas; o grid é
re-rasterizado e recortado, mas crescer de novo pode revelar traços que estavam fora (não é pixel
oculto do raster, que é descartado em definitivo).

---

## F45 — Ignorar interações do Windows Ink [ENTREGUE]

Pedido do usuário em 2026-12-12: "verificar a possibilidade de ignorar as interações do windows ink
ou algo do genero". Peso P/M (investigação; pode terminar em mitigação parcial ou em "não dá"). Não
muda pixels: filtra a entrada antes do traço.

Objetivo: com caneta no Windows, desenhar sem que os gestos do Windows Ink (toque de dedo ou palma,
pressionar e segurar, flicks) virem traço, clique ou navegação, mantendo pressão, inclinação e
azimute da caneta como hoje.

O código das três etapas foi entregue em 2026-12-12 (log de entrada, filtro de toque e de mouse
copiado, `DisableWindowsInkFeedback`): ver [`done.md`](done.md), "F45".
Conferido no Windows pelos testadores, com mesas Gaomon e Huion (2026-12-29).

O cursor que demorava a aparecer ao levar a caneta (sem clicar) para outra parte da interface não voltou
a ser relatado (2026-12-29); a causa nunca foi confirmada. Se voltar: `DRAW_INPUT_LOG=1` (Aplicativo → Ver Logs, tag
`Entrada`) e `DRAW_INK_FEEDBACK=1`, que pula a função e deixa comparar.

**Gate de saída:**
- Caneta: o mesmo traço de hoje (mesmos pixels, mesma pressão/inclinação; GoldenReplay sem
  regenerar).
- Dedo ou palma encostando na tela não pinta, não navega e não abre menu; o botão da caneta continua
  funcionando.
- Linux/Wine sem mudança de comportamento; nenhum `<Q*>` novo no motor (G3 = 0).
- Teste feito na máquina Windows do usuário (o Wine não reproduz o Windows Ink).

---

## F48 — Teclas modificadoras e botões da caneta configuráveis [ENTREGUE]

Pedido de usuário em 2026-12-12 (mesa Huion H430P). Peso M. Não muda pixels do traço. F48a–F48d
(modelo, canvas lendo a tabela, botões da caneta e a aba "Teclas e caneta") entregues em
2026-12-12: ver [`done.md`](done.md), "F48".

Conferido no Windows pelos testadores (2026-12-29).

**Gate de saída:**
- Padrões de fábrica = comportamento de hoje, exceto o botão direito da caneta (não pinta mais; abre o menu do canvas).
- Tirar o Shift da reta e pôr o Shift no conta-gotas funciona e persiste entre aberturas.
- Botão da caneta: Mão, Conta-gotas e Atalho (ex.: Desfazer) funcionam por evento de tablet no
  teste de UI; nenhum deles deixa traço.
- G3 = 0, GoldenReplay sem regenerar, Windows/Wine com o mesmo resultado.

---

## F49–F58 — Frentes novas registradas em 2026-12-12 [restam F56–F58]

Sugestões do agente depois de ler o roadmap e conferir o código; o usuário pediu para registrar
todas em 2026-12-12. Nenhuma tem dependência obrigatória das outras. **Detalhar sub-fases e
decisões antes de começar cada uma**; os gates abaixo são o mínimo.

Já entregues (ver [`done.md`](done.md)): F49 (curva de pressão), F50 (abrir recente), F51 (girar e
espelhar o documento), F52 (mesclar visíveis e achatar), F63 (preenchimento por laço; era a F53
desta lista, número que ficou com o contorno de traço e de grupo) e o "fechar formas abertas" do
laço do balde. O que sobrou delas está nas pendências.

| Fase | Recurso | Peso | O que entrega | Cuidado |
|---|---|---|---|---|
| [ ] F56 | **Texto** | G | Escrever no canvas com as fontes do sistema | Fonte é do sistema: o mesmo texto pode sair diferente em outra máquina e no Wine |
| [ ] F57 | **Modo sem costura** (padrão repetido) | G | Pintar numa folha que se repete, para texturas e estampas | Mexe no carimbo do motor: goldens e medição |
| [ ] F58 | **Reamostrador próprio para o Ctrl+T** | M | Escalar/girar/distorcer sem depender do `QImage` | Muda os pixels do Ctrl+T de hoje (classe 3): antes/depois declarados |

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
`QImage::scaled`/`transformed` (`TransformTool::Reshape`). A borda escurecida já foi corrigida em
2026-12-24 (`done.md`, "F58"); o que resta aqui é não depender do reamostrador do Qt. Tempo em
4000×4000 medido (giro de 30°: 26 → 60 ms); **falta medir** o pico de memória dentro do programa.

**Entrega:** reamostragem própria, determinística, por ladrilho de destino (mapeamento inverso),
com pré-multiplicação correta e servindo também à máscara. **Gate:** identidade = mesmos pixels;
escala e giro comparados com o de hoje, com a diferença medida e declarada; mesmo resultado no
Linux e no Wine (hash); tempo e pico de RAM medidos numa camada de 4000×4000. **Por que importa:**
é a base da F39c (várias camadas com a mesma geometria, uma por vez) e do nó não destrutivo
adiado.

---

## F59 — Pressão da caneta sem Windows Ink (WinTab) [ENTREGUE]

Pedido de usuário em 2026-12-14 (mesa Gaomon MK10 Pro): com "Enable Windows Ink" desmarcado no
driver, o DRAW recebia a caneta como mouse e a pressão ficava fixa em 1.0. Peso P. A opção "Usar
WinTab" (Preferências → Caneta e teclas, só no Windows) foi entregue: ver [`done.md`](done.md),
"F59".

Conferido no Windows pelos testadores (2026-12-29). Se em alguma mesa o traço sair duplicado (o driver
entregando as duas APIs), manter o Windows Ink ligado e a opção desmarcada.

**Gate:** padrão (desmarcada) = comportamento de hoje; marcada no Windows com "Enable Windows Ink"
desmarcado, a pressão volta; a escolha persiste; GoldenReplay sem regenerar; build Linux e
Windows/Wine verdes.

---

## F60 — Quadro de referências estilo PureRef [EM ANDAMENTO — primeira versão entregue; falta conferência visual]

Pedido de usuário em 2026-12-14: algo como o PureRef no lugar da janela de referência de uma imagem
só (F29). Peso M. A janela não é documento: nada entra em camada, histórico ou exportação (I7).
F60a–F60e (modelo do quadro, várias imagens, navegação, transformar imagem, conta-gotas) entregues:
ver [`done.md`](done.md), "F60".

**Decisão do usuário (2026-12-14):** quadro livre, **sem persistência** por enquanto (a janela
começa vazia a cada sessão).

- [ ] **Falta:** conferência visual/manual numa sessão real (arrastar com mouse de verdade, muitas
  imagens, telas pequenas).

---

## F61 — Plugins e SDK [GUARDADA PARA DEPOIS — ideia para o futuro, sem decisão de como produzir (2026-12-29)]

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

**Decisões em aberto (do usuário)** — nada a decidir agora: o usuário disse em 2026-12-29 que
plugins ainda são uma ideia para o futuro e que não sabe bem como produzi-los. Quando voltar:
- Script, nativo ou os dois?
- Plugin dentro de sala coop: desligado, ou efeito enviado como pixels?
- Licença do SDK e se plugin pago é permitido.

**Gate de saída (por etapa):** plugin com defeito não derruba o programa nem corrompe o documento;
aplicar e desfazer devolvem os mesmos bytes; a suíte e os goldens não mudam com nenhum plugin
instalado; funciona no Linux e no Windows.

---

## F64 — Placa de vídeo (GPU), em BETA [EM ANDAMENTO — vista direto na janela, pincéis pesados e camada residente entregues; testado à mão em 2026-12-24 e em Windows + NVIDIA em 2026-12-29]

Objetivo do usuário: tela mais leve e pincel pesado mais rápido, como opção marcada BETA e desligada
de fábrica (Preferências → Desempenho). Como funciona hoje: [`docs/GPU.md`](../docs/GPU.md).
Medições, decisões e tentativas: [`done.md`](done.md), "F64 — GPU".

**Já entregue (2026-12-21/22):**
- **Vista (F64a/F64b):** direto na janela em qualquer zoom (opção ligada ao abrir o programa) ou, ligada no
  meio da sessão, só abaixo de 100% ou girada; sempre com papel opaco e em cores.
- **Pincéis (F64d):** dedo simples e com mistura, mistura dentro da ponta, pincel que carrega tinta,
  Desfoque, e os modos Cor, Pincel, Aquarela e Marcador **só com mistura perceptual ou de pigmento**
  (com a comum o processador já é rápido). Valem seleção e transparência travada.
- **Camada residente:** a camada riscada mora na placa durante o traço e volta aos ladrilhos ao
  soltar. Óleo Real de 5000 px, folha 9999², zoom de 10%: 754 → 14,3 ms por evento.
- **Escolha da placa, teto único de memória de vídeo** e devolução do que fica parado.
- **Uma decisão só** de quem pinta o traço (`DecideStrokeRoute`), com o motivo no HUD e nas
  Preferências.

**Conferido em 2026-12-22** (suíte 73/73; entradas da placa 14/14 na Radeon 610M; e uma comparação
de imagens do `CanvasWidget` em `offscreen`, processador contra placa, desenho de 3000×2000 com linhas
de 1 a 4 px, sete vistas, nas duas placas AMD):
- Desfazer, refazer e salvar/reabrir `.draw` depois do traço pela placa: exatos nas sete vistas.
- Borda da folha girada: diferença quase invisível. Emendas: dentes de poucos pixels em linha fina
  com a vista girada (0,01 a 0,02% dos pixels acima de 40 níveis).
- Com 10 camadas de linha por cima (28% de zoom, Óleo Real de 420 px), o primeiro evento custou 7,2 ms
  na RX 9070 XT e 23,7 ms na 610M, contra 32,2 e 29,7 ms no processador (uma rodada).

- Dois defeitos achados e corrigidos no mesmo dia (linhas finas que mudavam durante o traço; textura
  da camada recusada que o traço seguinte tomava por pronta): `done.md`, §3.17.

**Falta conferir:**
- [ ] **NVIDIA** com driver proprietário no Linux.
- [x] **Windows + NVIDIA** (RTX 5060, 2026-12-29): pincel de 5000 px em folha 9999² sem travar, fora o
  primeiro traço da sessão (`done.md` §3.29).
- [ ] **Simetria e sala pela placa.** Hoje são recusadas. A cópia da camada na placa precisa saber
  quando o processador escreveu num ladrilho **durante** o traço: entre traços ela já sabe, pelo
  ladrilho dividido (`done.md` §3.24).
- [ ] **Fita e Cerdas.** São os pincéis caros que sobram no processador (138,6 e 44,8 ms por evento em
  5000 px) e os difíceis: não são um carimbo por passo. Seguem no processador também borracha,
  caneta binária, tinta molhada, contorno, sketch e pintura na máscara.
- [ ] **F64c — compor os ladrilhos na placa.** A F64b, de que dependia, está pronta. **Prioridade baixa:** compor e pintar
  somavam 16% do evento no pior caso medido, e a camada residente já tirou o maior custo do traço.
  Só os modos de conta inteira saem exatos; os outros pedem teste por tolerância.

**Limites declarados:**
- O pixel gravado difere do processador: até 4 níveis nos pincéis e até 8 no Desfoque, cuja conta não
  é a mesma. Replay e goldens valem só no processador.
- Durante o traço residente, quem lê os ladrilhos da camada vê o estado de antes do traço (a
  miniatura do navegador atrasa até soltar).
- Fora do traço residente, com a vista pela placa, a repintura custa mais no pincel leve (~0,5 contra
  ~0,07 ms por evento) e, no gigante, reenvia os ladrilhos sujos (~7 ms com a folha 4K inteira suja).
- Se o driver da placa reiniciar no meio de um traço, o que ainda não tinha voltado aos ladrilhos se
  perde (falta de memória não: o traço reserva tudo no começo, `done.md` §3.18).
- As demais dívidas técnicas estão em `docs/GPU.md` §9.

**Gate de saída:** as conferências acima feitas e registradas; com as opções desligadas, os pixels de
hoje (GoldenReplay sem regenerar); entradas da placa verdes (`ctest -R '^(Gpu|.*\.Gpu$)'`); G3 = 0,
G5 vazio, G6 = 1, G7 sem crescimento.

---

## F65 — Borracha que respeita áreas fechadas [PRONTO EM TODOS OS PINCÉIS — o resto conforme o uso]

### O que o protótipo faz (etapa 1, feita em 2026-12-29)
- "Não atravessar as linhas" em Mais, só na borracha, desligada de fábrica. É de cada pincel salvo e vai no
  arquivo dele, no estado da ferramenta e na sala (protocolo 16).
- Vale o comportamento 2: o traço fica na área onde começou. Cada área vale sozinha, inclusive a que duas
  formas dividem, e a beirada da folha também fecha.
- A linha é a das camadas de referência. Sem nenhuma visível, apaga normalmente e avisa no canto do canvas (no
  primeiro uso real a camada não estava marcada e parecia que a opção não funcionava).
- Começando em cima da linha, vale o ponto vazio mais próximo dentro do raio do pincel.
- A área entra 2 px por baixo da linha, para não sobrar franja na borda suave, sem passar para o outro lado.
  Apagando a própria camada de referência, a linha fica.
- Soma com a seleção da pessoa, sem mexer nela.
- Código: `tools/stroke_area` (a área) e `BrushEngine::BeginStrokeArea` (calcula uma vez por traço, então mão
  livre, Shift, simetria e sala passam pelo mesmo cálculo). A detecção do balde passou para o motor.
- Provas: `StrokeArea`, `StrokeAreaUi` e o caso da borracha em `CoopDocument`.

**Espera no começo do traço** (medida com `DRAW_STROKE_AREA_BENCH=1` no `StrokeArea`, área quase do tamanho
da folha): 1920×1080, 9 ms; 4000×3000, 61 ms; 9999×9999, 0,5 s. Com simetria, cada cópia calcula a sua. Se
incomodar, guardar a área entre traços enquanto a referência não muda.

### Fechar vãos (etapa 2, feita em 2026-12-30)
- "Fechar vãos (px)" aparece embaixo da opção quando ela está ligada: 0 a 32 px, desligado de fábrica. Usa a
  mesma vedação do balde (F23d): a área para no meio da abertura e volta até a linha nos cantos.
- Fica no pincel, no estado da ferramenta e na sala (ainda protocolo 16, que não saiu em nenhuma versão).
- Espera no começo do traço, com vão 0 / 8 / 32: 1920×1080, 9 / 9 / 12 ms; 4000×3000, 56 / 59 / 83 ms;
  9999×9999, 0,47 / 0,50 / 0,71 s.

### Pincéis e placa de vídeo (etapa 3, feita em 2026-12-30)
- A mesma opção, com o mesmo fechar vãos, em todos os pincéis. Dedo e Desfoque também: o Óleo Real é do modo
  Dedo com tinta própria, e deixá-lo de fora seria estranho.
- Pincel que pega cor da folha pode trazer a cor do vizinho ao passar por cima dele, como já acontece com
  seleção: só a escrita é limitada.
- A ferramenta Formas ignora a opção (o preenchimento não passa pelo pincel).
- Na placa a área vai como uma seleção por máscara (`DabAccelerator::BeginStroke` recebe onde o traço pode
  escrever). Contra o processador (`GpuDab`, Óleo Real, óleo e Borrão): diferença máxima de 1 nível por canal.

### A ideia original

Pedido do usuário em 2026-12-27. **Nada aqui é contrato ainda:** é o ponto de partida, e tudo pode mudar
depois do primeiro protótipo na mão de quem desenha. O que está em "Direção" é a preferência de hoje.

**O exemplo:** um borrão preto, dois quadriláteros de linha azul por cima, que se cruzam, e a
borracha passando em linha reta (Shift) por tudo. O preto some no caminho da linha e fica intacto dentro dos
quadriláteros.

**Hoje:** é preciso selecionar a área antes (varinha, laço), inverter a seleção, apagar e desfazer a seleção.
A ideia é a borracha fazer essa separação sozinha.

**Onde ajuda:** limpar o que vazou em volta de um personagem sem tocar na cor de dentro; apagar o fundo atrás
de uma peça; acertar a sombra de uma parte sem comer a vizinha.

### Direção (conversa com o usuário)
- Uma opção da borracha, provavelmente na aba "Mais", para traço à mão e linha reta.
- A linha que separa costuma estar em **outra camada**, a do lineart. O caminho natural é a camada de
  referência, que o balde já usa (F23c). Assim a linha não se confunde com a borda da própria pintura.
- Funciona como uma seleção: a área fechada fica protegida. A linha, se estiver na camada em que se apaga,
  provavelmente também.

### Formas de se comportar (a escolher testando)
1. **Proteger o que é fechado:** apaga tudo, menos dentro das áreas fechadas. É a do exemplo.
2. **Ficar na área onde o traço começou:** começou fora, não entra; começou dentro, não sai. Cobre o exemplo
   e também a limpeza por dentro.
3. **Escolher as áreas:** um toque marca quais ficam protegidas, para desenho com muitas formas.

A 2 parece a melhor para começar: uma regra só, sem opção a mais. A confirmar no uso.

### De onde vem a linha
| Origem | Bom para | Problema |
|---|---|---|
| Camada de referência | lineart separado | precisa marcar a camada |
| Todas as camadas visíveis | não preparar nada | a borda da pintura também vira parede |
| Uma cor, pelo conta-gotas | linha e pintura na mesma camada | borda suave mistura as cores |
| Camada de Linework | linha exata, sem depender de pixel | só para quem usa Linework |

Primeira versão: só a camada de referência. As outras entram se fizerem falta.

### Ajustes possíveis (nenhum obrigatório)
- **Fechar vãos:** linha com abertura pequena conta como fechada, como no balde (F23d).
- **Folga:** parar um pouco antes da linha ou avançar um pouco por baixo dela.
- **Tolerância:** quanto uma linha clara ou transparente ainda segura.
- **Mostrar a área** protegida por cima do desenho antes de apagar.
- **Tecla para ignorar** a proteção no meio do trabalho.
- **Pincel também:** pintar sem sair da área usa o mesmo cálculo e pode ser tão útil quanto a borracha.
  Depois, talvez Dedo e Desfoque.

### Perguntas em aberto
- Sem camada de referência marcada: avisar, usar as camadas visíveis ou apagar normalmente?
- Forma dentro de forma (um olho dentro do rosto): cada área vale sozinha?
- A área que os dois quadriláteros dividem é uma terceira área ou parte dos dois?
- Uma linha que encosta na beirada da folha fecha uma área?
- A opção é de cada pincel salvo ou da ferramenta inteira?

### Caminho técnico provável
- Calcular a área uma vez, no começo do traço, e usá-la como seleção temporária: o carimbo já obedece à
  seleção. Recalcular a cada carimbo pesaria.
- Somar com a seleção do usuário, sem trocá-la nem criar passo no histórico.
- Aproveitar a detecção do balde (`tools/bucket_detect`) em vez de escrever outra.

### Riscos a olhar cedo
- Espera no começo do traço em folha grande (9999²), pior com fechar vãos.
- Contorno sem apagar em volta da linha, por causa da borda suave.
- Replay e sala: o resultado depende da camada de referência naquele momento. O traço leva a área pronta ou
  quem recebe calcula de novo? Os pixels têm de ser os mesmos dos dois lados.
- Pincelada pela placa de vídeo: conferir se obedece à seleção temporária.

### Etapas sugeridas
1. Protótipo: borracha, camada de referência, comportamento 2, sem ajustes. O usuário testa e decide o resto.
2. Fechar vãos (feito). Folga e a área à mostra, conforme o que incomodar no uso.
3. Pincel (feito) e outras origens de linha.

**O mínimo para considerar pronta:** o exemplo do pedido sai certo à mão e com Shift; com a opção desligada,
os pixels são os de hoje; desfazer volta em um passo; anfitrião e convidado terminam iguais.

---

## F66 — Salas online do Draw Coop [EM ANDAMENTO — funciona pela internet; faltam medições e abrir ao público]

Entrar numa sala sem VPN nem porta aberta. O servidor é outro projeto (`draw_server`); lá ficam o
contrato (`docs/CONTRATO.md`) e as etapas S5 e S6, que são estas.

**Como funciona (2026-12-28)**
- A `CoopConnection` só conhece `CoopTransport`, um fio de bytes, e o anfitrião recebe convidados de um
  `CoopListener` (`net/coop_transport.hpp`). Há duas versões: TCP e servidor de salas. O protocolo do
  coop (15), as filas e a cifra não mudaram.
- `WebSocketLink` é um cliente WebSocket próprio sobre `QSslSocket`. O `QWebSocket` não serve: não tem
  como pausar a leitura (quem manda não espera) e não dá acesso às opções do socket. De quebra, nenhum
  módulo novo do Qt entra nos pacotes.
- `RoomListener` mantém o controle da sala, atende quem bate e, se o servidor cair, volta com a chave de
  dono e o mesmo convite. `PeerKey` é o `visitor` do contrato: senha errada conta por pessoa.
- Fechar a sala no servidor derruba os canais na hora, então o "close" sai 1 s depois do aviso.
- As telas (2026-12-29; formulários `forms/coop_*.ui`, cores em `theme/project/coop_theme`), sem "IP",
  "porta" ou "anfitrião" nos textos principais:
  - **Desenhar junto** (`coop_rooms_dialog`): um campo aceita convite ou endereço e diz o que entendeu;
    embaixo, as salas abertas, com a situação por extenso e a senha na própria linha. "Criar uma sala"
    é a segunda página: quem tiver o convite, qualquer pessoa ou quem está na rede (exige senha).
  - **Convite pronto** (`coop_invite_dialog`): não trava o DRAW e mostra quem já entrou.
  - **Sala** (`coop_room_panel`, painel `DockRoom`): conexão boa, lenta ou reconectando, pessoas,
    convite e sair; os milissegundos ficam em "Detalhes da conexão". Abre ao entrar e fecha ao sair. O
    rodapé resume, e o clique nele traz o painel. Quem entrou também copia o convite.
- **Expulsar e banir** (2026-12-29, `net/coop_host_remove.cpp`): no painel, o anfitrião abre o "⋯" ao lado
  do nome. Expulso pode voltar com o convite; banido não entra enquanto a sala durar.
  - O DRAW do convidado reconecta sozinho, então a sessão de quem saiu à força (`session_token`) é
    recusada na volta, e vale também para quem estava caído na hora.
  - O banimento é pelo `PeerKey`, ou seja, pela internet: quem divide a mesma conexão também não entra. A
    pergunta antes de banir diz isso. Quem já estava na sala fica, e volta de uma queda.
  - Só o anfitrião decide; o protocolo ganhou dois motivos de recusa (`Removed`, `Banned`), sem mudar a versão.
- O servidor é escolha da pessoa (`coop_server_dialog`; o que está em uso fica no `settings.bin`). Os
  outros ficam em `coop_servers.json`, na pasta de dados: `{"version":1,"servers":[{"name","address"}]}`,
  até 50. É o mesmo formato de "Abrir uma lista". O do DRAW não entra no arquivo; estragado, vira
  `coop_servers.json.estragado` e a lista recomeça com o que está em uso. Importar nunca troca o servidor
  em uso. A situação (Rápido, Bom, Lento, Acordando, Não responde) vem do `GET /health`, só com a janela
  aberta (`net/coop_room_probe`). Ao adicionar, o DRAW consulta o mesmo `/health` antes: lê `SERVER: nome` e
  `HEALTH: OK` (o servidor antigo diz só `ok`), e o nome vale quando a pessoa não digitou outro. Dormindo, fora do
  ar ou site que não é servidor do DRAW: avisa e deixa adicionar assim mesmo. Fora do
  padrão, o convite leva o servidor junto (`KXPT-7M2Q@salas.exemplo.com`); sem nada, vale o padrão de
  fábrica (`kDefaultServer`, em `coop_room_server.cpp`).
- `DRAW_ROOM_SERVER` troca o padrão. Com ela, `test_suite_net CoopOnlineRoom` roda a sessão completa
  contra um servidor de verdade; passou no Render, com TLS.

**Falta**
- [ ] Medir atraso e tráfego por pessoa, e se o cursor fica preso atrás dos ladrilhos no caminho
- [x] Sessão longa entre duas internets: horas desenhando como convidado, sem problema (2026-12-29)
- [x] TLS no AppImage (2026-12-29). A primeira v0.2.28_beta falhou num sistema sem o OpenSSL 3 (`TLS initialization failed`; com
  as bibliotecas dentro do pacote, conectou). O `build_appimage.sh` passou a levar `libssl` e `libcrypto` 3
  e a não exportar `LD_LIBRARY_PATH`; o `standard` gerado no GitHub conectou com o OpenSSL do sistema escondido


Por IP continua só TCP: certificado é de domínio, e a conexão já é cifrada pelo coop.

---

## F67 — Interfaces por zonas [EM ANDAMENTO — dá para escolher nas Preferências, desligado de fábrica]

**O que é:** uma interface é um valor (`InterfaceSpec`): nove zonas em volta do desenho, as peças de cada
uma e o que cada zona faz (fixa, some, borda, flutua). Clássico, Estúdio, Essencial e Imersivo são quatro
valores de fábrica; o usuário faz os dele. O editor disso é o Criador de interface.

**Regra desta frente:** quem abre o DRAW sem pedir nada vê a janela de sempre, com o tema de sempre. Nada
das zonas é criado. O campo de tema do arquivo `.interface` só vale com a opção da etapa 4 ligada.

**O que já existe** (`Program/src/ui/interface/`)

| Arquivo | Papel |
|---|---|
| `interface_spec` | o valor, o catálogo de peças e as quatro de fábrica |
| `interface_file` | `.interface` (JSON); arquivo estranho é recusado ou preso nas faixas |
| `piece_bank` | empresta os painéis de verdade da janela às zonas (nada é recriado) |
| `small_pieces` | peças que só repetem um comando: desfazer, zoom, tamanho, ferramentas em grade |
| `zone_frame` | uma zona: o que não cabe vai para o "»" |
| `live_shell` | reparte a janela, abre bordas e gavetas, Tab |
| `interface_arrange` | as mudanças de lugar no valor: pôr, juntar em aba, soltar, devolver |
| `panel_box`, `panel_stack`, `drag_strip` | a caixa com nomes em aba, a pilha com alturas e a beirada de puxar |
| `float_frame` | a janelinha, por cima do desenho ou janela do sistema |
| `drop_map`, `panel_mover` | onde cairia e quem arrasta (sem o arrastar do sistema) |
| `live_shell_arrange` | aplica o gesto na janela e avisa `arrangementChanged` |
| `interface_choice` | a escolha gravada: chave de fábrica ou nome do arquivo |
| `interface_thumbnail` | a miniatura, usada nas Preferências e no Criador |
| `interface_startup` | monta a escolhida ao abrir ou com a janela aberta; `DRAW_INTERFACE` passa por cima |

- Página: `preferences/interface_preferences_page` + `forms/interface_preferences_page.ui`.
- Pasta: `<dados do DRAW>/interface` (`*.interface` e `em_uso.json`), a mesma do Criador, que guarda
  configurações, recuperação e log dele em `<dados do DRAW>/criador`.
- Interface sem menu numa zona ligada não pode ser escolhida: não haveria como voltar às Preferências.
- `DRAW_INTERFACE=paineis` abre com os painéis de sempre, seja qual for a escolha.

- `StartMain::HandDockLayoutOver`: com as zonas ligadas, as gravações repetem o arranjo de painéis que já
  existia. Sem isso, abrir uma vez por zonas gravaria todos os painéis como fechados.
- **Painéis móveis** (2026-12-31): pelo nome, vai para outra coluna, em aba com outro ou solto; a janelinha
  guarda vários. Navegador e Recentes saem da Cor puxando a aba. Mexer numa de fábrica cria a cópia
  "Meu …"; escolher a de fábrica de novo é o "restaurar". Altura é proporção entre vizinhos; só quem foi
  puxado além do que cabe tem altura exigida, e a coluna rola.
- No Wayland o programa não escolhe onde uma janela do sistema aparece: por isso o solto fica dentro do DRAW
  de fábrica, e a janela separada pode reabrir em outro ponto.
- Testes: `InterfaceZonesUi`, `InterfaceChoiceUi`, `InterfacePanelsUi` e `InterfaceStressUi` (gestos ao acaso,
  arrasto interrompido, reabrir).

**Etapas** (uma por vez; a janela de sempre continua sendo o padrão até a 5)

1. **Escolher no programa.** [FEITA em 2026-12-31] Preferências → Interface; vale no OK, também a volta
   aos painéis de sempre: `LiveShell::Uninstall` devolve cada peça (`piece_bank_return.cpp`, o construtor do
   `PieceBank` ao contrário), desliga os visuais limpos (`LeaveCleanLook`) e `StartMain::TakeDockLayoutBack` repõe o
   arranjo guardado. Visual novo que só as zonas ligam precisa da volta dele. Prova: `InterfaceReturnUi` (a janela
   fica igual à de antes, ponto por ponto).
2. **O que ainda não acompanha as zonas.** [FEITO em 2026-12-31] Layouts, Preferências, Sala e o
   canvas solto numa janela: com ele fora, nenhuma zona se esconde (`LiveShell::CanvasIsAway`), porque a principal
   vira só painéis. Prova: `InterfaceFloatingCanvasUi`.
   *Pronto quando:* cada um funciona nas quatro ou some do menu com explicação.
3. **Uso real.** Desenhar com caneta em Essencial e Estúdio; ajustar distância da borda, tempo de fechar e
   o que cada uma traz. Bordas e gavetas precisam de caneta de verdade: o teste só imita o ponteiro.
4. **Tema por interface.** Primeira parte feita: a troca com o programa aberto alcança todos os painéis, e há
   dois temas novos ao lado do Soft Graphite, que segue de fábrica e igual pixel a pixel
   (`theme/theme_presets_draw.cpp`, escolhidos em Preferências → Tema). Quem se pinta fora da folha da janela
   usa `theme/live_theme`: `Style` (estilo próprio), `Icon` (ícone que se redesenha) e `Tone` (cor pensada
   para fundo escuro). `theme/app_palette` leva as cores aos diálogos. Prova: `ThemeLiveUi` (trocar = abrir já
   nele). Os tamanhos ainda pedem reabrir.
   [FEITO em 2026-12-31] As cores da interface valem no DRAW com a opção de Preferências → Interface (também na
   aba Cor do Criador), desligada de fábrica (`interface/interface_colors`). O `draw.theme` da pessoa nunca
   recebe essas cores; mexer na aba Tema desliga a opção. Prova: `InterfaceColorsUi`.
5. **Criador dentro do DRAW.** [FEITO em 2026-12-31] `Program/src/ui/creator/`. É o mesmo executável com
   `--criador <interface>`, noutro processo: ele monta uma segunda `StartMain` para fotografar, e duas no mesmo
   processo dividiriam ajustes, recuperação e log. Peça nova do DRAW aparece nele sozinha. `creator_link` leva
   "usar" e "salva" ao DRAW aberto (QLocalSocket); se um fechar, o outro segue, e a escolha está em disco.
   Testes: `InterfaceCreatorUi` e `InterfaceCreatorLinkUi`.
   Falta: o Clássico por zonas no lugar dos painéis encaixados.
   *Pronto quando:* nada que dá para fazer hoje com os painéis se perde (soltar, empilhar, lembrar).

**Gates** (2026-12-31): G5 vazio de novo (`ui_icons.cpp` dividido; os botões das Camadas foram para
`common/ui_icons_layer_buttons.cpp`). G7 de `ui` foi de 1221 a 1330 nesta frente, e essa alta fica declarada: são
constantes com nome (cores derivadas em `theme_shades`, miniatura, amostra do pincel), a tabela de matizes do
Criador, o desenho dos ícones em SVG (`piece_icons`) e metades triviais. A borda de 1 px usa `common/border_rect.hpp`.

**Riscos a olhar cedo:** a placa de vídeo (a vista muda de pai ao montar as zonas), dois monitores, letra
grande no Windows.

**Barra do Estúdio** (2026-12-31). Peças `atual`
(`interface/brush_chip`: o pincel em uso, com o traço dele; o clique abre `brush_picker`, com busca, tag,
traço de cada pincel e a estrela de favorito), `pinc` (`interface/brush_strip`: um atalho para cada favorito,
os que couberem, o resto num menu) e `suav` (o nível do estabilizador). Os traços vêm do motor
(`brush/brush_sample`), um por volta do laço de eventos, e só vivem enquanto a janelinha está aberta. Cópia do Estúdio com a barra intocada
ganha a nova ao abrir (`revisao` no arquivo); barra que a pessoa arrumou fica como está. Coluna de painéis
solta usa toda a altura e se puxa por cima e por baixo (`altura` da zona). **Alfinete**
(`zone_frame_pin`, `live_shell_pin`): presa, a gaveta encosta e a borda fica à vista (`ZoneSpec::ModeInUse`);
o Tab tem o seu, separado (`pinned_in_immersive`). Coluna fixa com painéis também pode ser solta. As setas de listas e campos de
número (`BuildArrowRules`) valem em todo tema menos no Soft Graphite, que fica como sempre foi.

**Essencial com o pincel em cima** (2026-12-31). `atual` abre a segunda barra; Desfazer foi para a de cima.
Pincéis, Básico e Mais ajustes saíram da coluna da direita para uma gaveta à esquerda, ao lado das
ferramentas: tudo do pincel fica de um lado só. A janelinha ganhou a amostra grande, tamanho mínimo e dureza
(`interface/brush_adjust`, os mesmos deslizantes do Básico, repetidos) e o Editor de pincel. As cópias antigas
são atualizadas em `interface/interface_upgrade`, e só nas zonas que a pessoa não arrumou.

**A barra muda com a ferramenta** (2026-12-31). `PieceFitsTool` (`interface/tool_options`) diz que peça serve para
cada ferramenta; a que não serve fica no lugar dela, escondida, e não vai para o "»" (`ShownPiece::idle`). A peça
`ferr` traz as ferramentas irmãs e os ajustes principais, como espelhos dos controles do painel: ajuste novo entra
em `SettingsOf`. Quem muda opção calando os sinais do controle avisa por `ToolPanelWidget::toolOptionsSynced`. A
barra cabe inteira em 1366 px com qualquer ferramenta, e o desenho não sai do lugar. Prova: `InterfaceToolBarUi`.

**Pincéis, Camadas e Cor limpas** (2026-12-31). `PieceBank::UseCleanPanels` liga o visual; a janela encaixada nunca liga e
fica como era. Em Camadas (`LayerPanelWidget::UseCleanLook`), as travas são botões, a cor da camada e o contorno
têm cada um o seu menu, e os controles são os MESMOS da barra de sempre, mudados de lugar
(`layer_property_bar_clean`). O cadeado da linha usa a trava que o motor, o arquivo e a sala já tinham sem botão;
na janela encaixada ele está no menu de contexto. Na Cor, `RecentColorStrip` fica entre a roda e os valores.
Nos pincéis (`ToolPanelWidget::UseCleanLook`), a célula pede o traço ao se pintar (`strokeNeeded`) e a paleta
desenha um por volta do laço (`brush_palette_strokes`); quem sai da vista solta a imagem, então a memória é a de uma
tela. Os tamanhos prontos (`BrushSizeStrip`) ficam no alto do Básico. As abas da Cor usam `UseSegmentedTabs`; a de
Recentes sai arrastando, sem botão. Prova: `InterfaceCleanPanelsUi`.

**Ordem das abas** (2026-12-31): `tab_drop` olha a fileira debaixo do ponteiro e responde antes do `drop_map`; uma
linha na própria fileira mostra onde a aba entra. A ordem dentro da Cor fica em `InterfaceSpec::color_tabs`
(`abas_da_cor` no arquivo; vazia = a de sempre). Navegador e Recentes soltos na fileira ou no meio da Cor voltam a ser
abas dela; a aba da Roda, puxada para fora, leva a Cor inteira. Prova: `InterfaceTabOrderUi`.

**Favoritos nas zonas** (2026-12-31): a barra antiga fica guardada, e com ela sumiam os favoritos e as teclas deles.
`FavoriteTools` os mostra no fim da coluna das ferramentas, menos quando a interface já tem a peça "pinc"; quem guarda
a lista continua sendo a `ToolStripWidget`, e as teclas passam a ser da janela (`SetShortcutHost`). Os tamanhos
prontos mostram a ponta (`BrushTipSample`), sempre com tinta cheia. Prova: `InterfaceFavoritesUi`.

**Retoques das barras** (2026-12-31, revisão 5 das de fábrica). Peças novas: `novo` (+), `tema`, `press`, `simet`,
`guia`. Com o + ou os favoritos na barra, as abas só ocupam o que usam (`ZoneFrame::TabsHugContents`). O botão de tema
guarda o tema de cada lado em `draw-claro.theme` e `draw-escuro.theme`, para a volta devolver o da pessoa. A pressão
desligada vale só na sessão e religa em interface sem o botão. Ctrl+Alt+Home está no registro de atalhos e só age com
interface por zonas. A barra de menus do Qt esconde todos os nomes quando fica mais baixa do que pede: ver
`LeastHeightOf`. Testes gravam tema em pasta própria (`DRAW_THEME_FOLDER`). Prova: `InterfaceTouchesUi`.

**Clássico no nível da janela de sempre** (2026-12-31): colunas com a largura das antigas (o desenho não perde lugar
em 1366 px), alturas de fábrica que favorecem Pincéis e Básico, `×` nos painéis (reabrir pelo menu Painéis devolve ao
lugar: `ClosePanelAt`/`ReopenPanel`) e a grade de tamanhos virou o "…" das bolinhas. Nas
zonas a lista Layout mostra as interfaces (`interface/layout_picker`): o `+` guarda a atual com um nome, "Arrumar painéis
como de fábrica" volta à de origem, e Preferências → Painéis explica. Telas de 1280×720 a 1024×600: as quatro cabem; sem
lugar, saem para o "»" primeiro tema, interface e imersivo, e o desfazer por último. Uso real testado e
aprovado pelo usuário em 2026-12-31. Falta só trocar o padrão: hoje quem não escolheu nada abre nos painéis encaixados
(`ChosenInterface` vazio), igual a quem os escolheu de propósito. Prova: `InterfaceClassicUi`.

**Padrão de fábrica** (2026-12-31, decisão do usuário): `Welcome::FirstChoices` já marca a Clássico na primeira
abertura, e pular fica com ela. Quem já usava não muda: sem escolha gravada, continuam os painéis.

**Menus** (2026-12-31): em todo tema menos o Soft Graphite, que fica idêntico (`ThemeFields::HasRoomyMenus`). A folha
dá o respiro; `common/menu_finish` faz o que ela não alcança (canto transparente e atalho cinza à direita, pintado por
cima do que o Qt desenhou); `main_window/menu_icons` põe ícone só nos comandos principais. Os ícones são traçados na
hora (`ThemedStrokeIcon`): com imagem guardada, os menus já abertos somavam 1,3 MB; assim, 0,5 MB. Prova: `MenusUi`.
Para depois: busca de comandos e recentes com miniatura.

**Boas-vindas** (`Program/src/ui/welcome/`). Abre antes de a janela existir, para ela já nascer no idioma, no
tema e na interface escolhidos; por isso a chamada fica no `main.cpp`. Aparece quando não há `settings.bin` nem
`workspaces.bin`; terminar ou pular grava o idioma, e é isso que faz não voltar. Quem abre pela primeira vez
começa no DRAW claro ou escuro, conforme o sistema; quem já usava não é tocado. Ajuda → Boas-vindas mostra de
novo, e ali fechar no meio devolve tudo. Sem tela (`offscreen`) ela não aparece. Prova: `WelcomeUi`.

## F68 — Dispositivos locais como participantes (coop local sem sala) [IDEIA — 2026-12-31, não esclarecida]

> Registrado a pedido do usuário. Ainda **não** é um plano fechado, não tem contrato nem gate, e não
> está na lista do `ROADMAP.md` para programar. Antes de virar frente, responder as decisões em aberto.

**A ideia:** detectar os eventos de cada dispositivo de entrada como um **participante cooperativo local**,
sem a sala aberta. Mouse, caneta, controle estilo Xbox, volante com pedais e marcha, manche/HOTAS e afins
seriam coisas separadas: cada um com cursor, ferramenta/cor e traço próprios no mesmo documento, podendo
desenhar junto. Botões e eixos teriam mapeamento editável, com um padrão por classe para os aparelhos mais
comuns (Xbox-like; volante; manche).

**O que já existe para reaproveitar:**
- `CanvasPointerEvent` / `CanvasPointerHandler` já unificam mouse e tablet (pressão, tilt, timestamp).
- `ui/canvas/canvas_input_filter` já separa `Mouse`/`Pen`/`Touch` por `QPointerDevice`; falta a identidade
  do dispositivo individual.
- `BrushEngine` já aceita camada alvo explícita e roda vários motores por gesto (simetria F41e; Host do Coop).
- `CoopCursorOverlay` já desenha cursores de outros participantes; serve de molde para os locais (só vista, I7).
- `ShortcutRegistry` já tem ações com id textual estável para mapear botões (ex.: `edit.undo`).
- O padrão de botão da caneta (`DRAWINP1`, F48) e os anexos com magic+CRC do `settings.bin` servem de molde
  para os perfis de dispositivo (ex.: um `DRAWDEV1`, a definir; o `.draw` não mudaria).

**O que embala (nada decidido):**
- **Identidade por SO:** Windows (Raw Input/XInput), X11 (XInput2); **Wayland agrega** mouse/caneta (libinput
  não entrega qual aparelho gerou o evento); ler evdev direto pede regra udev/permissão. Gamepad/joystick via
  evdev/js é por dispositivo.
- **Backend de controle/volante/manche:** o build não liga módulo de gamepad; ou APIs nativas por SO ou
  vendorizar lib (SDL3/HIDAPI) — decisão de dependência, pesa no Windows/Wine.
- **Analógico é relativo:** controle/volante não têm posição absoluta; exige cursor virtual com deadzone/curva
  no `ui/`, gerando `StrokePoint` com timestamp do evento (motor determinístico I8; GoldenReplay não muda).
- **Concorrência e undo:** hoje há um traço aberto por vez e transação/histórico global; dois desenhando junto
  pedem estado de preview por dispositivo e regra de desfazer.
- **Sala aberta:** o que um dispositivo local faz dentro de uma sala (bloquear, ou contar como o participante
  local).
- **Toque continua fora** (F45), a menos que se decida o contrário.

**Decisões em aberto:**
1. Ferramenta/cor/camada: por dispositivo (sugerido: ferramenta e cor próprias, camada ativa compartilhada)
   ou tudo compartilhado?
2. Desfazer: um `Ctrl+Z` global (último gesto de qualquer aparelho) ou desfazer por dispositivo?
3. Mouse + caneta: dois participantes por padrão, ou opção em Preferências ("usar como dispositivo separado")
   para não quebrar o cursor único no uso normal?
4. Em sala: bloqueia dispositivos extras ou agrupa como o participante local?
5. Dependência: só APIs nativas ou vendorizar SDL3/HIDAPI?
6. Escopo da primeira entrega: controle genérico + mouse/caneta, ou já incluir volante e manche?

**Limites e riscos já vistos:** Wayland limita identidade; volante/manche não têm mapeamento universal (Xbox é
o mais padronizado, o resto é por classe HID + calibrável); polling analógico (até ~1000 Hz) precisa coalescer
na UI; testes automatizados só com eventos sintéticos (hardware real vira conferência à mão no Windows/Wine).
Tamanho aproximado se virar frente: **G** (dá para fatiar; rascunho: detecção+mapeamento → cursor/preview por
dispositivo → perfis padrão e Preferências → relação com a sala/replay).

---

## Pendências herdadas de fases concluídas

Itens que continuam abertos. O contexto, as medições e o que já foi **tentado e recusado** estão
em [`done.md`](done.md); antes de repetir uma otimização, ler lá a lista "Tentado e recusado".

### Recursos e conferências

- [x] **Máscara na sala** (F25): criar, pintar, conferir dos dois lados e desfazer, testada à mão em 2026-12-29.
- [x] **Convidado que cai enquanto recebe o canvas** (F44): testado à mão em 2026-12-29; desligando e ligando a
  internet, ele reconecta. Quem não volta sai da sala em até 2 minutos (`kSnapshotTimeoutMs`).
- [x] **F38** (grupos aninhados, entregue): sessão de coop com grupo dentro de grupo testada em
  2026-12-29. Pintar numa camada dentro de um grupo oculto
  continua permitido: as ferramentas olham só o olho da própria camada.
- [ ] **Importar brush** (`.sut`, Clip Studio) — peso G. O `.sut` é um arquivo SQLite (tabelas de
  parâmetros + ponta PNG embutida): exige ler SQLite (dependência nova, também no build Windows) e
  mapear parâmetros sem documentação aberta.
- [ ] **F24 (PSD, entregue):** PSB (versão 2) é recusado como versão não suportada; recorte em cima
  de pasta (o "Sylvanas" fica com erro médio 1,8); efeitos de camada e camadas de ajuste não existem
  (desde 2026-12-24 avisa ao abrir, como dos canais ilegíveis e dos modos de mesclagem sem par); o gravador não grava 16 bits, efeitos nem a cor do papel.
- [ ] **F34 (entregue), extras opcionais:** desenhar o ícone no mini-canvas do editor e a
  preferência "ao lado / no lugar" da amostra; atalhos de teclado "Favorito 1..N" (o registry da
  F12 não tem ação por posição). O conflito de atalho entre pincel e programa foi corrigido em
  2026-12-24, ver `done.md`.
- [ ] **F39 (entregue):** o pico de memória de um gesto grande em várias camadas não foi medido.
- [ ] **F46 (`.kra`, entregue; leitura de arquivos reais corrigida em 2026-12-24, ver `done.md`):**
  mistura em luz linear não existe no DRAW. A máscara de transparência foi conferida contra o Krita 6
  em 2026-12-24 (0 de diferença).
- [ ] **Ctrl+T e Mover** (achados na análise da F39 em 2026-12-12; os três primeiros foram
  corrigidos, ver `done.md`). Sobra:
  - no Ctrl+T a tinta molhada do trecho seca (o plano de umidade guarda relógio, não cor); não há
    teste próprio para isso;

### Draw Coop

- [ ] **F14, peso do commit na rede** (traço como diferença e fila limpa entregues em 2026-12-17,
  protocolos 9 e 10; ver `done.md`). Segue aberto: delta (balde, mover, filtros, liquify, colar)
  vai inteiro para quem assiste; zlib 6 não foi adotado (medido: 23% a 27% menos em pintura, tempo
  de compactação não medido); a fila do convidado para o anfitrião não é limpa. Não medido: sala
  real pelo relay, Wine, tempo do CRC no convidado.
- [ ] **F14, desfazer na sala** (corrigido em 2026-12-17, ver `done.md`). Segue sem desfazer na
  sala: estrutura de camadas e Linework (o `Ctrl+Z` passa por cima). Não medido: memória do
  anfitrião com a fila de desfazer cheia numa sala real.
- [ ] **F14, Ctrl+Z do convidado na hora.** Desde 2026-12-29 ele tira o traço certo com qualquer
  atraso (ver `done.md`), mas o traço só some quando a resposta volta: 415 ms com 200 ms por
  sentido, em fio simulado. Mostrar antes da resposta pede guardar o estado anterior no convidado e
  voltar atrás numa recusa. Limites do que está entregue:
  - pintar por cima, no mesmo ladrilho, antes de o Ctrl+Z sair: o anfitrião recusa, com aviso; o
    passo continua na fila e sai depois de desfazer o traço de cima;
  - retomada que precisa do documento inteiro: o Ctrl+Z que ainda esperava se perde.
- [ ] **F14, duas pistas de envio:** medido só em fio simulado, não no relay de verdade; os pontos
  do traço do convidado continuam na pista comum; sobra cerca de 1,5 s de atraso do cursor a
  1 Mbit/s.
- [ ] O ramo `!from_suspended` (a retomada chega antes de o Host notar a queda) não tem teste que
  o force: no Linux ele não acontece sozinho, no Windows acontecia por acaso neste teste.

### Desempenho

As medições e o que foi feito estão em [`done.md`](done.md), seção "Desempenho e testes (dezembro
de 2026)".

- [ ] **Óleo Real médio: a absorção é o gargalo** (medido em 2026-12-18, `--bench
  sweep_oil_real_mid`: 600 px, 3840×2160, 60 eventos, 329 carimbos de 2,4 ms). 60% do traço é
  `SmudgeMixPatch::Update` (absorver a tinta sob a ponta) e 39% é pintar; no pincel de 5000 px a
  proporção se inverte (29% e 70%). A absorção rende 4,5× com 12 núcleos (a pintura, 9,6×): por
  carimbo ela mexe em ~64 MB e as threads disputam memória. A divisão dinâmica das linhas já foi
  feita (−9 a −12%). **O que sobra:** mexer em menos dados por carimbo, o que muda pixels
  (absorver em resolução menor acima de certo tamanho de ponta): só com comparação visual e
  goldens regenerados com auditoria; ou mudar o layout do estado do patch (separar chaves de
  valores), sem mexer na precisão. O laço do dedo comum (`smudge_source.cpp`) ainda usa fatias
  fixas e não foi medido. Já recusados (ver `done.md`): cantos do patch, espera ativa, desligar
  o cache por posição e quantizar as bandas em `int16`.
- [ ] **Mistura de cor**: o dedo pigmento custava ~1,8× o Normal (não medido de novo depois de
  2026-12-24, quando a conta passou a SSE2 bit a bit). **Tentativa recusada em 2026-12-09**: memo exato de `DecodeMix` teve ~28% de
  acerto, e o custo de montar a chave comeu o ganho.
- [ ] **Dedo gigante lento**: riscar de ponta a ponta uma folha 3840×2160 com o Óleo Real de
  5000 px leva 1238 ms (`--bench sweep_oil_real`, 2026-12-24; eram 1363 ms antes do SSE2 e 3225 ms no começo). **Ainda trava**:
  sobram 41 carimbos de folha inteira, ~43 ms cada, e o tempo agora é a conta de pigmento por
  pixel. A tela já acompanha o traço e a janela não fica mais presa (ver `done.md`, "Traço pesado").
  A conta em SSE2 foi feita em 2026-12-24 (−9%) e o perfil ficou espalhado, sem um ponto quente só. Já
  recusados (ver `done.md`): mais threads, cache de cores maior, `DecodeMix` em linha, espaçar
  mais os carimbos. **O que ainda falta:**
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
  - *Forma automática com pincel pesado*: o redesenho sai em fatias desde 2026-12-30 (ver `done.md`),
    e em sala desde 2026-12-31. A menor fatia é um carimbo.
  - *O anel do cursor* já fica na caneta enquanto há fila, mas só é repintado entre dois itens:
    com carimbos de 100 ms ou mais ele anda no ritmo dos carimbos. Saída barata a decidir: mostrar
    o cursor do sistema (uma cruz, movida pelo compositor) enquanto a fila estiver atrasada.
  - *O aviso da forma automática* ("mova para ajustar, solte para aplicar") pode aparecer atrasado enquanto há fila.
  - *Em sala do Draw Coop* a fila vale desde 2026-12-31, e no anfitrião o traço de um convidado é
    pintado em fatias (`net/coop_host_stroke.cpp`, medições no `done.md`); a menor fatia é um ponto do
    traço.
  - *Pincelada em segundo plano*: mantida por decisão do usuário (2026-12-29), desligada de fábrica
    (caixa experimental em Preferências → Desempenho, ou `DRAW_STROKE_WORKER=1`). Mexer em outras
    coisas deixou de travar a janela em 2026-12-30 (ver `done.md`). Falta para sair de prova: conferir
    com a mesa de verdade; decidir se a silhueta serve para pintar; fazer os botões do painel de
    camadas esperarem só o que precisam (hoje todos esperam, porque nem todos usam transação); traço
    em outra camada sem esperar o anterior; teto de memória com volta para o caminho de sempre;
    cancelar; forma automática, simetria, máscara, régua e sala; recortar a silhueta na folha; passar
    um verificador de corrida de threads.
- [ ] **Mover livre** (arraste no ritmo da tela entregue em 2026-12-23, ver `done.md`): sobra o
  custo de 3 camadas cheias de 4096² com a folha inteira à vista (~30 ms por quadro: deslocar e
  recompor). O ganho do Ctrl+T com ladrilhos divididos não foi medido à parte. Se o arraste for
  interrompido sem soltar nem cancelar, o teto da reserva de buffers fica alto até o próximo
  arraste terminar.
- [ ] **F20, Dedo e Desfoque sobre área vazia** (corrigido em 2026-12-15): o tempo do traço não
  foi medido. Ficaram de fora: dedo com mistura perceptual/pigmento ou tinta própria, e dedo que
  já carregou tinta e entrou no vazio (o patch dilui mas nunca zera).
- [ ] **Borda esfumada, resto**: sobra por pixel uma divisão, a consulta da queda radial e o hash
  do dither, todos escalares. Candidato: dois pixels por vez (mesmos bytes, laço bem mais
  delicado) ou ponto fixo (muda pixels: classe 4, goldens com auditoria). Medir antes onde está o
  tempo: o perfil desta rodada é anterior ao SSE2.
- [ ] **Alocação de ladrilho**: 256 KB via `aligned_alloc` + `memset` a cada ladrilho novo.
  Candidato: reserva de ladrilhos reaproveitados.
- [ ] **Banda de memória**: cada ladrilho lê a camada ativa e a base e grava a superfície, 256 KB
  cada. Candidatos: compor linha a linha direto na superfície (sem o acumulador de 256 KB) e
  pular a mistura quando o ladrilho só tem a camada ativa. Medir com `perf` (precisa de
  `sudo sysctl kernel.perf_event_paranoid=1`) antes de escolher.
- [ ] **Primeira montagem da base**: 1,6 ms por ladrilho com 11 camadas embaixo. Só pesa no
  primeiro traço sobre uma área ainda não composta.

### Revisão de otimização (2026-12-11, código conferido)

Candidatos a medir, com a regra de sempre (antes/depois, mesma máquina, mesmos pixels). Os três
primeiros são o mesmo problema da F40 visto pelo lado do desempenho.

- [ ] **Carga de tinta a 64 px** (já no `done.md`): o custo está em `ApplyMixPixel`/
  `StampTile_SmudgeMix` e no `LoadCell` por célula do patch. Candidatos a medir, bit a bit:
  `DecodeMix` em lote/SIMD (ver a pendência "Mistura de cor"); `EncodeMemo` de 256 para 512/1024
  entradas só se a taxa de acerto subir; preencher a célula de carga pronta e copiar quando
  `load.amount == 1`. Gate: `--bench carry_ink` 64/200/600 e os hashes de
  `BrushEditorEngine`/`Bristles` sem regenerar.

## O que este roadmap **não** inclui

Filtros adicionais, ORA, 16-bit por canal, o mapeamento para os chunks vetoriais do `.sai2`
(declarado fora da F8d) e **desfazer livre multiusuário** no modo cooperativo (a F14 cobre só desfazer
o próprio último commit). São trabalho linear ou escopo futuro que **não** bloqueia as outras frentes.

> Três restrições valem sempre: mexer em `LayoutSnapshot` (I10 / inviolável 7) só com campo novo no fim
> + versão, mantendo `draw_layout.bin` v1 legível; o valor numérico de `ToolId` é persistido (nunca
> reordenar o enum); e perfis de layout reaproveitam `saveState()`/`restoreState()`, sem serializador novo.
>
> Goldens de pincel só se regeneram com auditoria: causa (commit) + medição antes/depois registradas
> (ver F13/E4 em [`done.md`](done.md)).

---

## F69 — Referências mais livres [PRONTA]

Pedido do usuário: a janela de referências era fechada demais para dar vontade de usar. O desenho
aprovado junta um quadro com abas e uma mesa em volta do desenho.

**Parte 1, a janela** (em `src/ui/dialogs/reference_*`):

- **Quadros em abas** (`ReferenceShelf`): a lista fica em `references/boards.json`. O primeiro quadro
  continua sendo o `board.json` de antes, sem conversão; os outros são `board-<id>.json`. Com a lista
  estragada, os quadros achados na pasta voltam a aparecer. Só o quadro aberto fica na memória.
- **Puxadores na imagem** (`ReferenceGrips`), **Arrumar** em fileiras (`ArrangeReferences`, não muda
  nada se usado duas vezes) e **desfazer** próprio de 40 passos (`ReferenceUndo`), que não entra no
  histórico do desenho. Com o quadro em uso, Ctrl+Z, Ctrl+V e Delete são dele (`KeymapManager`).
- **Presa num canto** (`ReferenceDock`) por cima do desenho, ou em janela separada. Sem o alfinete, recolhe.
- Medido em 2026-12-31 (Debug, sem tela, 1440×900): abrir vazia +1,2 MB; 9 imagens de 1600×1200 +67 MB
  (66 são os pixels delas); trocar para um quadro vazio devolve, +1,9 MB. Redesenhar mexendo: 0,47 ms.

**Limite conhecido**: num canto de baixo, a janela cobre parte da barra de utilidades das interfaces
por zonas. De fábrica ela abre em cima, à direita.

**Parte 2, a mesa** (em `src/ui/references/` e `src/ui/dialogs/reference_item*`):

- **Em cada imagem**: espelhar, P&B, recortar (a original fica inteira), trazer para a frente e as cores dela.
  No quadro, também notas e riscos. Tudo vai no mesmo JSON; quadro antigo abre igual.
- **Soltas** (`ReferenceDesk`): cartões filhos do canvas, em coordenadas do documento. Recebem mouse e caneta
  sem passar nada ao desenho, e têm desfazer próprio. Cada arquivo tem a sua mesa em `references/mesa`;
  documento sem nome só guarda na memória, até ser salvo.
- **Ligada** (`link`, um retângulo do documento): o mesmo ponto aparece dos dois lados; grade, linhas e
  a imagem transparente saem por cima do desenho (`CanvasWidget::SetReferenceMarks`), nunca nos pixels dele.
- **Detalhe** (`ReferenceDetail`): a referência e o desenho na mesma escala; não lê a folha com um traço aberto.
- Medido em 2026-12-31 (Debug, sem tela, 1600×950): passo de vista 0,21 ms sem soltas, 1,22 ms com 4 de
  1600×1200 (+30 MB) e 0,18 ms com elas escondidas.

**Segunda volta (igual ao mockup)**: etiqueta com o nome na parte ligada, fio pontilhado, ponto gêmeo com a cor, Detalhe
com nome, controle e legendas, e "Ver em Quatro Tons" (`ViewState::tones_view`, só a vista; passa pelo processador).
Pôr solta **muda de lugar**, não copia; ao fechar um desenho sem arquivo, as soltas dele voltam para o quadro.
A nota é escrita na própria folha (`ReferenceNoteEditor` é só o texto, por cima).

**Ficou de fora**: a lupa em cima das soltas.
