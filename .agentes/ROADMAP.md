# ROADMAP — o que falta no DRAW

> Aqui fica o que está **por fazer**, cada frente com o seu **gate de saída** mensurável.
> O que já foi entregue (F0–F21, F23, F24, F26–F31, F34, F35, F37–F39, F46, F47, F49–F53, F62, F63
> e as partes prontas das frentes em andamento) está em [`done.md`](done.md);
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
- **Meta de fluidez proposta, a confirmar pelo usuário:** até 8 ms por evento no núcleo em 12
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
- As opções do liquify (modo, força, dureza, pressão) não são gravadas: voltam ao padrão ao abrir o
  programa. O tamanho é gravado, como o dos pincéis.
- A malha do campo tem 4 px: pincel menor que 8 px não existe, e o anel do cursor mostra o tamanho
  do slider mesmo abaixo disso.
- Guia, régua e simetria do traço não valem para o liquify.

### Decisões em aberto

Nenhuma além da meta de fluidez. Respondidas pelo usuário em 2026-12-17: camadas Linework **ficam
de fora** e as camadas são escolhidas **por pasta e por seleção múltipla, as duas**.

---

## F24–F34 — Recursos de conforto e paridade [restam F25, F32 e F33]

Escopo aceito pelo usuário em 2026-12-09. Não há dependência obrigatória entre elas. Detalhar
sub-fases e gate de saída antes de começar cada uma. Pesos medidos no código em 2026-12-09
(P < M < G): F25 M/G, F32 G; F33 é só uma ideia para o futuro.

Já entregues (ver [`done.md`](done.md)): F24 (PSD, abrir e salvar), F27 (simetria, pela F41e), F31
(réguas de perspectiva, pela F41c) e F34 (organizar pincéis e favoritos, F34a–F34f). O que sobrou
da F24 e da F34 está nas pendências, no fim deste arquivo.

| Fase | Recurso | O que entrega | Cuidado |
|---|---|---|---|
| [ ] F25 | **Máscara de camada** (primeira versão, em estado inicial; ver abaixo) | Esconder e revelar sem apagar pixels | Um compositor só (I6); desfazer (I2), `.draw` versionado (I10), coop |
| [ ] F32 | **Camadas de ajuste** | Matiz/saturação, brilho e curvas sem alterar os pixels | Mexe no compositor: medir antes e depois; `.draw` versionado (I10) |
| [ ] F33 | **Timelapse** — *opcional, menor prioridade* | Gravar o processo do desenho | A pessoa já pode gravar a tela. Não descartado; só depois de todas as outras |

F32 e F33 não começaram (conferido no código em 2026-12-12): não há camada de ajuste nem timelapse.

### F25 — Máscara de camada [EM ANDAMENTO — primeira versão entregue em 2026-12-12, em estado inicial]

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

**O que falta:** o usuário ainda não listou. O mínimo conhecido são os limites declarados:
- **Em sala do Draw Coop a máscara não vale**: criar, excluir, aplicar e pintar nela avisam e não
  executam (a máscara não trafega). Falta mensagem própria.
- Durante o gesto do Ctrl+T a prévia mostra os pixels sem a máscara; só ao confirmar ela volta.
- Ainda não há como **ver a máscara em cinza**, nem miniatura dela, nem a paleta virar tons de
  cinza ao pintar nela: a pessoa escolhe preto, branco ou cinza na roda de cores normal.
- Balde, degradê, preencher e limpar seleção sempre agem nos pixels, mesmo com o alvo na máscara.
- Sem desativar a máscara por um instante, sem miniatura dela (o botão é um ícone) e sem máscara
  em pasta ou em Linework.
- Ao pintar na máscara não há forma automática (F26).
- `.sai2` continua sem máscara (aviso ao salvar). Um build antigo que abra um `.draw` novo com
  máscara a mostra invertida.
- Fita (ribbon) na máscara segue acumulando como preto.

---

## F36 — Atalhos de conforto pedidos pelo vakim [EM ANDAMENTO — código entregue; faltam as conferências abaixo]

Pedido do vakim em 2026-12-10, repassado pelo usuário. Só interface: não muda o motor de pincel
(I8) nem o formato de arquivo. F36a (setas movem o que está sendo movido ou transformado), F36b
(`[`/`]` no registry) e F36c (Ctrl+Alt + arrastar ajusta tamanho e densidade) entregues em
2026-12-12: ver [`done.md`](done.md), "F36".

**Falta conferir:**
- [ ] **F36a:** medir se segurar a seta com Mover enche o histórico (I3; na conferência de
  2026-12-12 cada toque era um item que copiava os ladrilhos da camada) e, se encher, juntar
  toques seguidos num item só.
- [ ] **F36a:** o teste do Ctrl+T confere a caixa, não os pixels depois de confirmar (gate: N
  toques = arrastar N px, mesmos pixels).
- [ ] **F36b:** conferir `[`/`]` no teclado ABNT2 (onde ficam em outra posição) e no Wine.
- [ ] **F36c:** testar no KDE/Wayland do usuário (alguns ambientes Linux tomam Ctrl+Alt+arrastar
  para si) e no Windows/Wine.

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

## F40 — Biblioteca de pincéis, texturas, paletas e referências [EM ANDAMENTO — primeira versão entregue]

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

## F41 — Referência integrada: board, conta-gotas, guias e simetria [EM ANDAMENTO — faltam board, conta-gotas, régua curva, replay da simetria e F41g]

Pedido do usuário em 2026-12-11: "Referência integrada. Board de referências, conta-gotas de imagem,
grade de perspectiva, régua, simetria — sem sair do app." Peso M/G. Reaproveita a janela de
referência da F29 e absorveu F27 (simetria) e F31 (réguas de perspectiva). Guias e board são
apresentação (I7); simetria e encaixe mudam pixels e precisam ser determinísticos (I8).

**Já entregue** (ver [`done.md`](done.md), "F41"): perspectiva de 1, 2 e 3 pontos (F41c), régua reta
e régua livre (parte da F41d) e simetria local com espelho livre (F41e), em 2026-12-12; simetria na
sala do Draw Coop (parte da F41f, protocolo 9), em 2026-12-17.

**Ponto de partida do que falta** (conferido no código em 2026-12-11):
- `reference_window` (F29) abre **uma** `QImage`, com zoom, giro e conta-gotas
  (`SetPickMode`/`PickColorAt` emitem `colorPicked`); não há board, abas nem várias imagens.
- O conta-gotas do canvas (`canvas_pointer_handler.cpp`) e o da referência são caminhos separados;
  Alt no canvas pega do documento, nunca da referência.
- O board pode reaproveitar a biblioteca de referências da F40e (id, tags, miniatura).

**Sub-fases:**
- [ ] **F41a — Board de referências.** Várias imagens numa janela só (miniaturas/abas, arrastar
  para reordenar, fechar), cada uma com zoom e giro próprios; arrastar arquivo para dentro
  (pendência da F29) e escolher uma imagem para o conta-gotas. Layout do board nas preferências do
  usuário, nunca no `.draw`.
- [ ] **F41b — Conta-gotas de imagem integrado.** Um só atalho/modo pega cor da referência ativa (ou
  da imagem sob o cursor, no board) e do canvas; a origem aparece no cursor/selo. O `Alt` do canvas
  continua pegando do documento; o da referência não pinta nem cria histórico. Reaproveitar
  `reference_window::PickColorAt` e o mesmo sinal `colorPicked` das F29/F30.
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
- *Guias (F41c/F41d):* a guia é da janela do canvas (I7): não é salva, não é por documento e não
  reinicia ao trocar de documento (decisão 1 abaixo segue aberta). Só traço de pincel encaixa;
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
  (aí o resultado oficial do anfitrião substitui a prévia ao soltar; não testado no Wine); duas
  janelas de verdade numa sala e caneta de verdade não foram testadas; pintar na máscara segue
  fora da sala, com ou sem simetria. Todos na sala precisam da mesma versão (protocolo 9).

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
leitura (snapshot quando preciso). PSD aproveita a F24.

**Já entregue** (ver [`done.md`](done.md), "F42"): PNG com transparência (F42a) e exportar camada
por camada (F42b). Limite declarado da F42b: no arquivo por camada, modo de mesclagem e recorte
não saem. Ficou da F42a para a F42f: prévia com xadrez e escala/DPI.

**Ponto de partida do que falta** (conferido no código em 2026-12-11): não há PDF nem SVG; o
`Renderer` compõe o documento inteiro (`Renderer::CompositeRect`, I6); o autosave já usa snapshot
em worker (F8), e exportar de um documento em edição precisa da mesma ideia para não pegar um
estado pela metade.

**Sub-fases** (nesta ordem):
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

Pedido do usuário em 2026-12-12. Peso M. Só interface: não muda pixels (I8), não entra no desfazer
(I2) nem no coop. F43a–F43d (formato plugável, quadrado SV, triângulo e esfera cromática) e a cor
pelo teclado entregues em 2026-12-13: ver [`done.md`](done.md), "F43".

- [ ] **F43e — Integração e acessibilidade (parcial).** Faltam a **dica de cor** e a **lupa
  opcional**, funcionando com caneta, com o mesmo `colorChanged`/Hex para todos os formatos. O
  teclado entrou como seis ações de atalho editáveis (`paint.color_hue_up/down` etc.), em vez de
  setas/Home/End com foco na roda: dar foco de teclado à roda tiraria do canvas as teclas
  seguradas (Shift da reta, Alt do conta-gotas). "Trocar formato" já está no botão direito.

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

## F44 — Redimensionar o canvas atual [EM ANDAMENTO — primeira versão entregue]

Pedido do usuário em 2026-12-12: "redimensionar um novo tamanho de canvas para não precisar criar
um novo e sim mudar a resolução do atual". Peso M/G. Muda dimensões do documento e pixels visíveis:
entra no desfazer (I2) e, no coop, precisa de mensagem própria (I8).

Motor (F44a), desfazer num passo (F44b) e a ação **Imagem → Tamanho do Canvas...** entregues em
2026-12-12: ver [`done.md`](done.md), "F44".

**Falta:**
- [ ] **F44c — Diálogo e menu (parcial).** Falta a **prévia do retângulo novo** sobre o documento
  e a **proporção travada**. Largura, altura, DPI, trocar dimensões, presets, âncora e aviso ao
  diminuir já estão no diálogo.
- [ ] **Coop (resto da F44d):** hoje redimensionar fica **bloqueado** em sala, com aviso. Liberar
  exige mensagem com as novas dimensões e a réplica recusando ladrilhos fora dos limites.
- [ ] **Wine:** gate "mesmo resultado no Linux e no Wine" ainda não conferido.

**Gate de saída do que falta:** prévia e proporção com teste de UI por eventos; nos dois lados do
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

## F45 — Ignorar interações do Windows Ink [EM ANDAMENTO — falta o teste no Windows]

Pedido do usuário em 2026-12-12: "verificar a possibilidade de ignorar as interações do windows ink
ou algo do genero". Peso P/M (investigação; pode terminar em mitigação parcial ou em "não dá"). Não
muda pixels: filtra a entrada antes do traço.

Objetivo: com caneta no Windows, desenhar sem que os gestos do Windows Ink (toque de dedo ou palma,
pressionar e segurar, flicks) virem traço, clique ou navegação, mantendo pressão, inclinação e
azimute da caneta como hoje.

O código das três etapas foi entregue em 2026-12-12 (log de entrada, filtro de toque e de mouse
copiado, `DisableWindowsInkFeedback`): ver [`done.md`](done.md), "F45". Nenhuma foi conferida numa
mesa Windows de verdade (o Wine não reproduz o Windows Ink).

- [ ] **F45a — Medir o que chega.** O log existe (`DRAW_INPUT_LOG=1`, Aplicativo → Ver Logs, tag
  `Entrada`). **Falta a medição na mesa Windows do usuário**, com caneta e toque.
- [ ] **F45b — Ignorar toque e mouse sintetizado.** Feito sem desligar a síntese na aplicação
  inteira. Falta testar na mesa se a palma ainda pinta e se o toque de um dedo some.
- [ ] **F45c — Gestos do Windows Ink.** Implementado, aguardando teste no Windows
  (`DRAW_INK_FEEDBACK=1` pula a função, para comparar). Próximo passo se ainda incomodar: opção
  de API da mesa (Windows Ink × Wintab, `nowmpointer`). Relato em aberto: o cursor demora a
  aparecer ao levar a caneta (sem clicar) para outra parte da interface; causa não confirmada.

**Gate de saída:**
- Caneta: o mesmo traço de hoje (mesmos pixels, mesma pressão/inclinação; GoldenReplay sem
  regenerar).
- Dedo ou palma encostando na tela não pinta, não navega e não abre menu; o botão da caneta continua
  funcionando.
- Linux/Wine sem mudança de comportamento; nenhum `<Q*>` novo no motor (G3 = 0).
- Teste feito na máquina Windows do usuário (o Wine não reproduz o Windows Ink).

---

## F48 — Teclas modificadoras e botões da caneta configuráveis [EM ANDAMENTO — falta o teste na mesa]

Pedido de usuário em 2026-12-12 (mesa Huion H430P). Peso M. Não muda pixels do traço. F48a–F48d
(modelo, canvas lendo a tabela, botões da caneta e a aba "Teclas e caneta") entregues em
2026-12-12: ver [`done.md`](done.md), "F48".

- [ ] **Falta:** confirmar numa mesa de verdade (Huion H430P) que os botões da caneta chegam como
  direito/meio.

**Gate de saída:**
- Padrões de fábrica = comportamento de hoje, exceto o botão direito da caneta (não pinta mais).
- Tirar o Shift da reta e pôr o Shift no conta-gotas funciona e persiste entre aberturas.
- Botão da caneta: Mão, Conta-gotas e Atalho (ex.: Desfazer) funcionam por evento de tablet no
  teste de UI; nenhum deles deixa traço.
- G3 = 0, GoldenReplay sem regenerar, Windows/Wine com o mesmo resultado.

---

## F49–F58 — Frentes novas registradas em 2026-12-12 [restam F54–F58]

Sugestões do agente depois de ler o roadmap e conferir o código; o usuário pediu para registrar
todas em 2026-12-12. Nenhuma tem dependência obrigatória das outras. **Detalhar sub-fases e
decisões antes de começar cada uma**; os gates abaixo são o mínimo.

Já entregues (ver [`done.md`](done.md)): F49 (curva de pressão), F50 (abrir recente), F51 (girar e
espelhar o documento), F52 (mesclar visíveis e achatar), F63 (preenchimento por laço; era a F53
desta lista, número que ficou com o contorno de traço e de grupo) e o "fechar formas abertas" do
laço do balde. O que sobrou delas está nas pendências.

| Fase | Recurso | Peso | O que entrega | Cuidado |
|---|---|---|---|---|
| [ ] F54 | **Formas** (retângulo, elipse, linha) | M | Arrastar para desenhar a forma com o pincel ativo | Passa pelo motor de pincel (I8), sem segundo rasterizador |
| [ ] F55 | **Presets de degradê** | P/M | Guardar e escolher degradês; mais de duas cores | Formato versionado; padrão = degradê de hoje |
| [ ] F56 | **Texto** | G | Escrever no canvas com as fontes do sistema | Fonte é do sistema: o mesmo texto pode sair diferente em outra máquina e no Wine |
| [ ] F57 | **Modo sem costura** (padrão repetido) | G | Pintar numa folha que se repete, para texturas e estampas | Mexe no carimbo do motor: goldens e medição |
| [ ] F58 | **Reamostrador próprio para o Ctrl+T** | M | Escalar/girar/distorcer sem depender do `QImage` | Muda os pixels do Ctrl+T de hoje (classe 3): antes/depois declarados |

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
driver, o DRAW recebia a caneta como mouse e a pressão ficava fixa em 1.0. Peso P. A opção "Usar
WinTab" (Preferências → Teclas e caneta, só no Windows) foi entregue: ver [`done.md`](done.md),
"F59".

- [ ] **Falta:** confirmar numa mesa Windows de verdade que a pressão volta com o WinTab e que o
  traço não duplica quando o driver entrega as duas APIs (nesse caso, manter Windows Ink ligado e
  a opção desmarcada).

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

---

## F64 — Placa de vídeo (GPU), em BETA [EM ANDAMENTO — F64a e a primeira versão da F64d entregues em 2026-12-21]

Objetivo do usuário: tela mais leve e pincel pesado mais rápido, como opção marcada BETA. A placa
entra por etapas, e só a primeira não mexe no resultado do desenho.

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

- [ ] **Conferir a F64a a olho e no Windows.** Girar e afastar o zoom com a opção ligada num
  desenho de verdade (borda da folha, emendas, linework fino); rodar no Wine e numa máquina com
  placa integrada. Nada disso foi feito.
- [ ] **F64b — tirar a leitura de volta.** O canvas vira uma superfície da placa e as sobreposições
  vão por cima; é o que falta para a placa ganhar também em 100% (hoje 3,6 → 0,4 ms sem a leitura,
  medido no protótipo). Mexe na base do `CanvasWidget` e em todo teste que lê a tela: classe 3/4.
- [ ] **F64c — compor os ladrilhos na placa.** A composição do pincel gigante custa ~10 ms por
  carimbo (`huge`, ver `done.md`). A mesclagem inteira é exata na placa só para os modos de conta
  inteira; os outros precisam de teste com tolerância. Depende da F64b para não ler de volta.
**F64d — carimbo do Óleo Real pela placa (primeira versão entregue em 2026-12-21, por decisão
explícita do usuário).** Preferências → "Pintar o Óleo Real pela placa de vídeo (BETA)", desligada
de fábrica; `DRAW_GPU_STAMP=1` força. O motor ganhou uma interface sem Qt, `DabAccelerator`
(`brush/dab_accelerator.hpp`): com um acelerador aceito no começo do traço, a absorção do patch de
mistura e a conta por pixel do carimbo saem dele; o motor continua decidindo onde cai cada carimbo,
que ladrilhos ele toca, as cópias do desfazer e o que ficou sujo. Sem acelerador o motor é o de
antes (os testes exatos rodam assim). `GpuDabAccelerator` (`ui/brush_gpu/`) mantém a camada riscada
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

- [ ] **Conferir a F64d na janela e fora desta máquina**: riscar com o Óleo Real grande com a
  opção ligada (tela, desfazer, salvar e reabrir), placa integrada, Windows/Wine.
- [ ] **F64d, o resto dos pincéis**: modo Cor e dedo regular (já medidos no protótipo abaixo),
  depois Pincel/aquarela; simetria e sala pedem que a cópia da camada na placa saiba quando o
  processador escreveu nela (`Tile` já tem número de revisão).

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

---

## Pendências herdadas de fases concluídas

Itens que continuam abertos. O contexto, as medições e o que já foi **tentado e recusado** estão
em [`done.md`](done.md); antes de repetir uma otimização, ler lá a lista "Tentado e recusado".

### Recursos e conferências

- [ ] **F38** (grupos aninhados, entregue): falta uma sessão de coop com grupo dentro de grupo
  (ocultar o de cima e desfazer nos dois lados). Pintar numa camada dentro de um grupo oculto
  continua permitido: as ferramentas olham só o olho da própria camada.
- [ ] **Importar brush** (`.sut`, Clip Studio) — peso G. O `.sut` é um arquivo SQLite (tabelas de
  parâmetros + ponta PNG embutida): exige ler SQLite (dependência nova, também no build Windows) e
  mapear parâmetros sem documentação aberta.
- [ ] **F24 (PSD, entregue):** PSB (versão 2) é recusado como versão não suportada; canal que
  falha ao decodificar deixa a camada vazia sem aviso; 16 bits reduzidos pelo byte alto (sem
  arredondar); recorte em cima de pasta (o "Sylvanas" fica com erro médio 1,8); efeitos de camada
  e camadas de ajuste não existem; o gravador não grava 16 bits, efeitos nem a cor do papel.
- [ ] **F34 (entregue), extras opcionais:** desenhar o ícone no mini-canvas do editor e a
  preferência "ao lado / no lugar" da amostra; atalhos de teclado "Favorito 1..N" (o registry da
  F12 não tem ação por posição); conflito do atalho de um pincel com um atalho do app remapeado
  nas Preferências não é detectado (só os padrões de fábrica).
- [ ] **F39 (entregue):** o pico de memória de um gesto grande em várias camadas não foi medido;
  Windows/Wine não rodado.
- [ ] **F46 (`.kra`, entregue):** falta o teste do gate para nome com `../`, arquivo gigante e
  abrir → pintar → salvar `.draw` com o coop hospedando o documento.
- [ ] **F51 e F63 (entregues):** conferir no Wine.
- [ ] **F8**: editar 1 nó com área suja ampla custa 104,8 ms; cachear as amostras por traço.
- [ ] **F8**: Eraser por segmento, mover/transformar Linework.
- [ ] **F12**: atalhos fixos do canvas fora do registry (Espaço para pan etc.).
- [ ] **F23**: teste de sala (coop) de ponta a ponta para o balde.
- [ ] **Ctrl+T e Mover** (achados na análise da F39 em 2026-12-12; os três primeiros foram
  corrigidos, ver `done.md`). Sobra:
  - a **umidade** continua fora do item de desfazer do Mover;
  - no Ctrl+T a tinta molhada do trecho seca (o plano de umidade guarda relógio, não cor); não há
    teste próprio para isso;
  - a borda provavelmente escurece ao escalar ou girar, porque a reamostragem do Qt mistura cor não
    pré-multiplicada com vizinho transparente (inferência por leitura do código; medir antes de
    afirmar — ver F58). Primeiro passo: um teste que reproduza; só então corrigir.
- [ ] **F29**: arrastar um arquivo para dentro da janela de referência (hoje só "Abrir..."); entra
  na F41a.

### Draw Coop

- [ ] **F14, peso do commit na rede** (traço como diferença e fila limpa entregues em 2026-12-17,
  protocolos 9 e 10; ver `done.md`). Segue aberto: delta (balde, mover, filtros, liquify, colar)
  vai inteiro para quem assiste; zlib 6 não foi adotado (medido: 23% a 27% menos em pintura, tempo
  de compactação não medido); a fila do convidado para o anfitrião não é limpa. Não medido: sala
  real pelo relay, Wine, tempo do CRC no convidado.
- [ ] **F14, desfazer na sala** (corrigido em 2026-12-17, ver `done.md`). Segue sem desfazer na
  sala: estrutura de camadas e Linework (o `Ctrl+Z` passa por cima). Não medido: memória do
  anfitrião com a fila de desfazer cheia numa sala real.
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
- [ ] **Mistura de cor**: o dedo pigmento ainda custa ~1,8× o Normal. Próximo: `DecodeMix` em lote
  (SIMD), bit a bit. **Tentativa recusada em 2026-12-09**: memo exato de `DecodeMix` teve ~28% de
  acerto, e o custo de montar a chave comeu o ganho.
- [ ] **Dedo gigante lento**: riscar de ponta a ponta uma folha 3840×2160 com o Óleo Real de
  5000 px leva 1751 ms (`--bench sweep_oil_real`, 2026-12-18; eram 3225 ms). **Ainda trava**:
  sobram 41 carimbos de folha inteira, ~43 ms cada, e o tempo agora é a conta de pigmento por
  pixel. A tela já acompanha o traço e a janela não fica mais presa (ver `done.md`, "Traço pesado").
  Caminho que sobra para a velocidade: fazer a volta para cor em 4 pixels por vez em SSE2 com a
  mesma ordem de contas (laço delicado, ganho estimado e não medido de até ~14% do traço). Já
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
  - *Pincelada em segundo plano*: prova de conceito feita em 2026-12-18 (ver `done.md`), desligada
    de fábrica (caixa experimental em Preferências → Teclas e caneta, ou `DRAW_STROKE_WORKER=1`).
    Falta para sair de prova: conferir com a mesa de verdade (a última regra de espera só passou
    por teste automático) e decidir se a silhueta serve para pintar; proteger as operações de
    camada que não usam transação; teto de memória com volta para o caminho de sempre; cancelar;
    forma automática, simetria, máscara, régua e sala; recortar a silhueta na folha; passar um
    verificador de corrida de threads.
- [ ] **Mover livre** (resto da rodada de 2026-12-21, ver `done.md`): o arraste livre ainda zera e
  copia todos os ladrilhos a cada evento (~7 ms por camada de 4096×4096). Candidatos: não zerar o
  ladrilho de destino que será coberto por inteiro; refazer só no ritmo da tela. O ganho do
  Ctrl+T com ladrilhos divididos não foi medido à parte. Se o arraste for interrompido sem soltar
  nem cancelar, o teto da reserva de buffers fica alto até o próximo arraste terminar.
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
