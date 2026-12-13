# Plano_nodes — camadas avançadas em grafo de nós

> **Estado: proposta para revisão. Não é frente do roadmap e nada aqui está implementado.**
> Escrito em 2026-12-12 a pedido do usuário, com o código conferido nessa data. Só vira frente
> (com número próprio no [`ROADMAP.md`](ROADMAP.md)) depois de decisão explícita.
>
> Onde este documento diz "conta", é aritmética sobre constantes do código, **não medição**. Pela
> regra do projeto, nenhuma afirmação de desempenho aqui vale antes de um número medido.

---

## 1. Resumo

- **A ideia**: o documento deixa de ser só uma pilha de camadas e passa a ser um **grafo**: caixas
  (nós) ligadas por fios. Uma camada é um nó; ajuste de cor, desfoque, separar e juntar canais
  também são nós. O resultado de um nó pode alimentar vários outros.
- **Recomendação**: o grafo fica **por baixo**; o **painel de camadas continua sendo a tela
  padrão**. O editor de nós é uma segunda visão do mesmo documento, para quem quer montar coisas
  que a lista não expressa.
- **É viável**: nada no código impede, e várias peças já existem (§3).
- **Peso**: muito grande. Toca modelo do documento, compositor, cache, arquivo, coop, undo e
  interface. É a maior mudança de arquitetura desde a unificação do compositor (F3).
- **Risco principal**: o traço ficar pesado. Hoje o cache do compositor assume pilha; num grafo ele
  precisa ser refeito, e é ele que mantém o pincel leve.
- **Como começar sem apostar tudo**: um protótipo descartável (etapa N0, §8) que responde, com
  número, se o modelo se paga. Só depois dele se decide ir adiante.

---

## 2. A ideia

### 2.1 O quadro de referência

O desenho que originou este plano (quadro verde, lido da esquerda para a direita):

```
                    ┌─► RGB ───► AJUSTE ──┬───────► (ramo de cima) ───┐
                    │                     ▼                           ▼
ENTRADA ─► CAMADA ──┤                  JUNTAR ──► CAMADA ──► DESFOQUE ──► SAÍDA
                    │                     ▲
                    └─► ALPHA ─► AJUSTE ──┘
        
```

1. Uma camada é **dividida em dois ramos**: cor (RGB) e transparência (ALPHA).
2. Cada ramo recebe um **ajuste próprio**.
3. Um mapa em cinza (PROF., profundidade) controla o ramo da transparência.
4. Os dois ramos **voltam a se juntar** num nó.
5. O resultado segue para outra camada, passa por um **desfoque** e sai.
6. Um **ramo paralelo** sai do ajuste de cor e chega ao desfoque como segunda entrada (lido como
   máscara: onde desfocar). A leitura dos itens 3 e 6 não foi confirmada com o autor do quadro.

### 2.2 O que o grafo dá que a pilha não dá

| Recurso | Na pilha de hoje | No grafo |
|---|---|---|
| Efeito que não destrói os pixels | Não há: filtro altera a camada | Nó de ajuste/desfoque; os pixels originais ficam intactos |
| Uma fonte usada em vários lugares | Duplicar a camada (cópia que não acompanha) | Uma saída ligada a vários nós |
| Tratar cor e transparência em separado | Não há | Nós de separar e juntar canais |
| Uma imagem controlando outra | Só máscara e recorte, fixos na camada | Qualquer saída pode ser entrada de controle |
| Efeito sobre um conjunto de camadas | Não há | Nó depois do ponto em que elas se juntam |

### 2.3 O que não muda

- **Pintar continua igual.** Só o nó do tipo Camada guarda pixels e recebe pincel. Motor de pincel,
  estabilizador, tinta molhada, Linework, seleção e travar transparência não são tocados.
- **Quem nunca abrir o editor de nós não percebe diferença.** Um documento só com camadas vira
  uma cadeia simples e aparece no painel como hoje.

### 2.4 Por que não trocar o painel de camadas por um editor de nós

Compositores de vídeo e de render usam nós porque a imagem já existe e o trabalho é processá-la.
Pintando, a pessoa troca de camada centenas de vezes por sessão; achar uma camada numa lista é
mais rápido do que num grafo. Por isso a lista continua sendo a tela principal e o grafo é a
visão avançada.

---

## 3. Ponto de partida (conferido no código em 2026-12-12)

**Documento.**
- `Canvas` guarda as camadas em `std::vector<LayerPtr> layers_`, de baixo para cima, com
  `id_to_index_` para achar por id (`core/canvas.hpp`).
- Pasta é uma camada `LayerType::Folder`; os filhos apontam para ela por `ParentFolderId()`
  (`core/layer.hpp`).

**A camada já carrega "nós" embutidos.** Opacidade, modo de mesclagem, máscara (`MaskGrid`),
grupo de recorte e cor da camada são operações fixas dentro de `Layer`. O compositor as recebe
num `TileRef` com três ponteiros: `pixels`, `mask_pixels` e `clip_pixels`
(`render/renderer.hpp`). Na prática é um nó de três entradas com a fiação soldada.

**Compositor.**
- Uma entrada só: `Renderer` (I6). `ResolveTileLayers` monta a lista de `TileRef` do ladrilho
  uma vez; `BlendLayerRow` mistura linha a linha (`render/renderer.cpp`, `render/blend_row.hpp`).
- A composição é **paralela por ladrilho**, e cada ladrilho é independente dos vizinhos. Cada
  ladrilho tem um trabalhador fixo (`TileOwner`), para o cache dele ficar quente entre carimbos.
- A pasta só multiplica a opacidade da pasta-mãe direta e respeita a visibilidade dela. Não é um
  grupo composto à parte, e não sobe a cadeia de pastas (bug registrado na F38).

**Cache de projeção.**
- Guarda, por ladrilho, o resultado de "todas as camadas abaixo da ativa"
  (`render/tile_projection_cache.hpp`, `ResolveOrComputeBaseProjection` em
  `render/renderer_tile.cpp`).
- Chave: ladrilho + id da camada do topo da base + um hash das revisões da base.
- Orçamento: `kProjectionCacheTotalBytes` = 384 MB, dividido entre os trabalhadores (cada um com
  cache privado).
- **Esse desenho pressupõe pilha**: "abaixo da ativa" só existe numa lista ordenada.

**Filtros.** `src/filters/` tem brilho/contraste, matiz/saturação e desfoque gaussiano
(`filter_runner.hpp`). São **destrutivos**: alteram os ladrilhos da camada, com prévia no diálogo.
`ComputeGaussianBlur` já calcula sem mutar a camada, o que ajuda a reaproveitar. O núcleo do
desfoque tem meia-largura `ceil(1,25 × raio)` (`FilterMath::ComputeGaussianKernel`) e é montado
com `std::exp` em ponto flutuante.

**Arquivo.** `.draw` versão 1 (`DRAW_VERSION`), com apêndices opcionais `DRAW_LINEWORK_1` e
`DRAW_WET_1` (`io/draw_format.hpp`). Um leitor antigo ignora apêndice que não conhece.

**Coop.** Protocolo versão 6 (`kProtocolVersion` em `net/coop_protocol.hpp`). O documento inicial
viaja como um `.draw` em memória. A árvore de camadas vai como estado completo (`LAYER_TREE`). O
Host é a verdade e os participantes terminam com canvas idênticos byte a byte.

**Desfazer.** `HistoryItem` cobre ladrilhos, estrutura de camadas, propriedades de camada,
Linework, recorte/redimensionamento e seleção (`core/history_manager.hpp`). Toda mutação passa
por `DocumentTransaction`.

**Quem lê a imagem composta fora da tela.** Exportador (`io/image_exporter.cpp`, usa o
`Renderer`), balde (`Renderer::ComposeTileStraight`), conta-gotas
(`Canvas::SampleCompositedPixel`, que hoje mistura só camadas raster visíveis, pixel a pixel, sem
máscara nem recorte), miniaturas e navegador.

**Frentes do roadmap que este plano absorve ou afeta.**
- Máscara de camada (F25): vira um caso do grafo.
- Nó de transformação não destrutivo (alternativa adiada da F39): é um tipo de nó deste plano.
- Grupos aninhados (F38), transformar várias camadas (F39), liquify (F22), abrir `.kra` (F46): o
  grafo muda o chão em que elas pisam.

---

## 4. Modelo proposto

### 4.1 Nó, porta e fio

- **Nó**: identidade estável, tipo, parâmetros, lista de entradas e uma revisão (para invalidar
  cache).
- **Porta de entrada**: cada nó declara quantas tem e para que servem (imagem, máscara, controle).
- **Fio**: liga a saída de um nó a uma porta de entrada de outro. Uma saída pode ter vários fios.
- **Saída do documento**: um nó único, o que vai para a tela e para a exportação.

Regras:
1. O grafo é **acíclico**. A ligação que fecharia um ciclo é recusada na hora.
2. Entrada sem fio vale imagem transparente.
3. Identidade segue o Inviolável 1: o nó Camada usa o `Layer::Id()` da camada; os outros nós tiram
   id do mesmo contador, para histórico, arquivo e coop terem um espaço de ids só.

### 4.2 Um tipo de fio só (primeira versão)

Todo fio carrega **ladrilhos RGBA de 256×256, alfa "straight"** (ADR-001), como as camadas de
hoje. Um "canal alfa" é uma imagem em cinza. Motivo: um formato único dispensa conversões e
permite reaproveitar `SparseGrid`, `Tile` e as rotinas de linha existentes.

### 4.3 Tipos de nó

| Nó | Entradas | O que faz | Classe |
|---|---|---|---|
| **Camada** | nenhuma | Fonte de pixels; é a `Layer` de hoje, onde se pinta | fonte |
| **Mesclar** | fundo, frente, máscara (opcional) | Mistura frente sobre fundo com modo e opacidade | por pixel |
| **Ajuste** | imagem | Brilho/contraste, matiz/saturação | por pixel |
| **Separar canais** | imagem | Duas saídas: cor (alfa cheio) e alfa (em cinza) | por pixel |
| **Juntar canais** | cor, alfa | Remonta a imagem | por pixel |
| **Máscara** | imagem, controle | Multiplica o alfa pelo controle | por pixel |
| **Desfoque** | imagem, controle (opcional) | Gaussiano; o controle diz onde e quanto | vizinhança |
| **Transformação** | imagem | Matriz afim viva (fora da primeira versão) | geométrico |
| **Saída** | imagem | Resultado do documento, sobre o papel | — |

A **classe** decide o custo:
- **por pixel**: o pixel de saída só depende do mesmo pixel das entradas. Cabe no esquema de
  ladrilhos independentes de hoje.
- **vizinhança**: precisa dos pixels ao redor, inclusive de ladrilhos vizinhos. É o caso novo (§5.4).
- **geométrico**: o ladrilho de saída vem de outro lugar da entrada. Mais caro ainda; adiado.

### 4.4 Como a pilha de hoje vira grafo

Cada camada vira um nó Camada mais um nó Mesclar, em cadeia:

```
Camada 1 ──► Mesclar ──► Mesclar ──► Mesclar ──► Saída
(papel)        ▲           ▲           ▲
            Camada 2    Camada 3    Camada 4
```

- **Opacidade e modo** viram parâmetros do Mesclar daquela camada.
- **Máscara** vira a entrada de máscara do Mesclar.
- **Grupo de recorte** vira um nó Máscara controlado pela camada-base.
- **Cor da camada** vira um Ajuste antes do Mesclar.
- **Pasta** continua "transparente" (só multiplica opacidade), para o resultado bater com o de
  hoje. Grupo composto à parte passa a ser possível, como opção nova.

**Gate obrigatório**: um documento antigo, aberto e convertido, compõe **os mesmos bytes** de
hoje. Sem isso não se troca o compositor.

### 4.5 Duas visões do mesmo documento

- **Painel de camadas**: mostra a cadeia principal como lista, como hoje. Trechos que não cabem
  numa lista (ramos, saídas com vários destinos) aparecem como um item único, "grupo de nós", que
  abre no editor.
- **Editor de nós**: mostra tudo. Criar, ligar, desligar e mover caixas.

Qualquer mudança numa visão aparece na outra, porque as duas editam o mesmo modelo.

---

## 5. Como avaliar o grafo (compositor)

### 5.1 Um compositor só (I6)

O `Renderer` passa a avaliar o grafo, e a pilha é o caso particular da cadeia simples. **Não ficam
dois caminhos de composição**: o antigo só é removido quando o novo bate byte a byte e em tempo
(§8, etapa N2), mas a convivência é curta e declarada.

### 5.2 Avaliação por ladrilho, sob demanda

1. Quando o grafo muda, monta-se um **plano de avaliação**: a ordem em que os nós são calculados.
   Isso acontece uma vez por mudança de estrutura, nunca por ladrilho.
2. Para compor o ladrilho `(tx, ty)`, a Saída pede esse ladrilho à sua entrada, que pede às suas,
   e assim por diante.
3. Cada nó trabalha em **linhas ou ladrilhos inteiros**, como `BlendLayerRow` faz hoje. Nenhuma
   busca de nó, camada ou ladrilho dentro do laço de pixel (Inviolável 4).

**Fusão de cadeia.** Um trecho linear de Mesclar ligado direto a Camadas é exatamente o laço de
hoje (`TileRef` + `BlendLayerRow`). O avaliador reconhece esses trechos e os executa num passo só,
sem ladrilho intermediário por nó. É o que mantém o documento comum tão rápido quanto agora.

### 5.3 Cache por saída de nó

O cache de hoje ("tudo abaixo da camada ativa") generaliza assim: **tudo que não depende do nó
em que se está pintando fica guardado, nos pontos em que se junta ao caminho que depende**.

- **Chave**: nó + ladrilho. **Validade**: hash das revisões das entradas e dos parâmetros.
- **Nem todo nó guarda resultado.** Guardam:
  1. as junções com o caminho do nó ativo (o equivalente do cache atual);
  2. saídas com mais de um destino (senão o ramo é recalculado por destino);
  3. nós caros (vizinhança).
- Nós por pixel em cadeia recalculam: guardar custaria mais memória do que o tempo que poupa.

**Conta de memória** (aritmética, não medição): um ladrilho ocupa 256 KB. Um canvas 4K
(3840×2160) tem 15×9 = 135 ladrilhos, ou cerca de 34 MB por nó com o canvas inteiro em cache. Os
384 MB de hoje comportariam uns 11 nós assim. Um grafo com muitos ramos e desfoques estoura isso;
o cache continua sendo LRU com teto, e o teto de RAM do topo do `ROADMAP.md` continua valendo.

### 5.4 Nós de vizinhança (o problema novo)

O desfoque do ladrilho T precisa da **entrada** nos ladrilhos vizinhos de T. Isso quebra duas
coisas de hoje:

1. **Região suja cresce.** Pintar num ladrilho suja, depois do desfoque, esse ladrilho mais uma
   margem do tamanho do núcleo. Com raio 50 px a meia-largura é 63 px: quase sempre entram os 8
   vizinhos.
2. **Ladrilhos deixam de ser independentes.** Hoje cada trabalhador tem cache privado e não lê o
   do outro. Os vizinhos de T pertencem a outros trabalhadores.

Solução proposta, **avaliação em níveis**: antes de calcular o desfoque, todos os ladrilhos de
entrada necessários são calculados em paralelo e guardados num cache só de leitura; depois os
ladrilhos do desfoque são calculados em paralelo lendo dali. Um nível termina antes de o seguinte
começar, então não há escrita concorrente e a saída não depende do número de threads (mesmo
critério de `tests/test_tile_composite.cpp`).

**Conta de custo** (aritmética, não medição): desfoque separável de um ladrilho faz
2 × 65 536 × (largura do núcleo) × 4 canais operações. Raio 10 px: cerca de 14 milhões. Raio 50
px: cerca de 67 milhões por ladrilho, vezes até 9 ladrilhos por carimbo do pincel. Isso
provavelmente não cabe no tempo de um carimbo. Saídas a medir:
- atualizar o desfoque em ritmo mais baixo durante o traço e fechar no fim do traço;
- trocar o gaussiano exato por aproximação de custo fixo (muda os pixels: exige decisão e golden
  próprio).

### 5.5 Sujeira

- Ladrilho alterado num nó Camada marca o mesmo ladrilho em todos os nós que dependem dele.
- Ao atravessar um nó de vizinhança, a marca cresce pela margem do nó.
- Mudar parâmetro de um nó marca todos os ladrilhos dele em diante (como mudar opacidade hoje
  invalida a coluna de projeção).
- Continua bitset de ladrilhos para traço, nunca caixa envolvente (regra do agente 04).

---

## 6. Impacto por subsistema

| Subsistema | O que muda | Peso |
|---|---|---|
| **Modelo** (`core/`) | Grafo de nós no `Canvas`, validação de ciclo, plano de avaliação, conversão pilha → grafo | G |
| **Compositor** (`render/`) | Avaliador, fusão de cadeia, cache por nó, sujeira, avaliação em níveis | GG |
| **Filtros** (`filters/`) | Núcleos passam a ler entrada e escrever saída sem tocar em `Layer`; os diálogos destrutivos continuam existindo | M |
| **Desfazer** (`core/`) | Tipos novos: criar/remover nó, ligar/desligar, mudar parâmetro. Guardam parâmetros, não pixels | M |
| **`.draw`** (`io/`) | Apêndice `DRAW_NODES_1` no padrão dos existentes, com round-trip (I10) | M |
| **`.sai2` e exportação** | Achatar o resultado e avisar, como o gravador já avisa para recorte e máscara | P |
| **Coop** (`net/`) | Mensagens de grafo (estado completo, no molde do `LAYER_TREE`), versão do protocolo sobe, prova de pixels idênticos entre máquinas | G |
| **Leituras pontuais** | Balde, conta-gotas, miniaturas, navegador passam a ler do avaliador | M |
| **Painel de camadas** (`ui/layers/`) | Lista passa a ser uma visão do grafo; item "grupo de nós" | G |
| **Editor de nós** (`ui/`) | Tela nova: caixas, fios, arrastar, ligar, painel de parâmetros | G |
| **Testes** | Equivalência pilha ↔ grafo por hash, determinismo com 1 e N threads, round-trip, coop | G |

Escala do roadmap: P pequeno, M médio, G grande, GG muito grande. São estimativas de leitura do
código, não de cronograma.

### 6.1 Arquivo: o ponto delicado

Um leitor antigo ignora o apêndice `DRAW_NODES_1` e vê só as camadas empilhadas. Para um documento
com ramos e efeitos, **a imagem abre diferente** (sem os efeitos), embora nenhum pixel pintado se
perca. As alternativas:
- aceitar e declarar (o arquivo continua abrindo em versão antiga);
- subir `DRAW_VERSION` quando o grafo não for uma cadeia simples, para a versão antiga recusar
  com mensagem clara em vez de mostrar outra imagem.

### 6.2 Coop: o ponto delicado

Para o recurso continuar "não destrutivo" no coop, cada máquina precisa calcular os nós e chegar
**aos mesmos bytes**. O motor de pincel já provou isso (`-ffp-contract=off`, 17 sessões idênticas
entre gcc, clang e MinGW). Os filtros **não têm essa prova**: o núcleo do desfoque usa `std::exp`,
que pode dar resultado diferente entre bibliotecas matemáticas de Linux e Windows. Antes de
replicar nós no coop:
- medir os filtros entre plataformas, como foi feito para o pincel;
- se divergirem, trocar por tabela ou aritmética inteira (muda pixels: golden próprio).

Também falta decidir quem pode editar um nó numa sala (hoje existe dono por camada).

---

## 7. Riscos

| # | Risco | Chance | Dano | Como reduzir | Como saber cedo |
|---|---|---|---|---|---|
| R1 | Traço fica mais pesado no documento comum | média | alto | Fusão de cadeia (§5.2); gate de tempo antes de trocar o compositor | N0 mede a cadeia simples contra o `Renderer` atual |
| R2 | Pintar acima de um desfoque trava | alta | alto | Atualização em ritmo baixo durante o traço; aproximação de custo fixo | Bench próprio na etapa N4, antes de expor o nó |
| R3 | Cache por nó estoura a memória | média | alto | LRU com teto; política de quais nós guardam (§5.3) | Contadores de acerto/erro por nó desde N0 |
| R4 | Desfoque quebra o determinismo entre threads | média | alto | Avaliação em níveis, cache só de leitura por nível | Teste de hash com 1 e N threads |
| R5 | Filtros dão bytes diferentes entre Linux e Windows | média | alto (coop) | Medir; tabela/inteiros se divergir | Rodar o medidor no Wine antes de N6 |
| R6 | Dois compositores convivem tempo demais | média | médio | Convivência só durante N2, com data de remoção | Gate G6 = 1 volta a valer no fim de N2 |
| R7 | Arquivo novo abre "errado" em versão antiga | certa | médio | Decisão explícita (§6.1) antes de gravar o primeiro arquivo | — |
| R8 | Escopo sem fim: cada nó novo é um recurso | alta | médio | Lista de nós da primeira versão fechada (§4.3) | Qualquer nó fora da lista vira frente própria |
| R9 | Interface confunde quem só quer pintar | média | médio | Lista continua padrão; editor é opcional | Teste com usuário depois de N3 |
| R10 | Frentes em aberto (F22, F25, F38, F39, F46) são feitas duas vezes | alta | médio | Decidir a ordem antes de começar (§9, decisão 1) | — |
| R11 | Protótipo vira produto sem passar pelos gates | média | alto | N0 é descartável por contrato; N1 recomeça do modelo | — |

O que **não** é risco: motor de pincel, GoldenReplay, tinta molhada, Linework e seleção. Eles
escrevem num nó Camada e não sabem que existe grafo.

---

## 8. Etapas

Cada etapa termina com o código verde e um gate medido. **Há dois pontos de parada**: depois de
N0 (nada foi mudado no produto) e depois de N3 (o produto fica coerente mesmo sem editor de nós).

- [ ] **N0 — Protótipo de avaliação (descartável).** Grafo montado em memória por teste, fora do
  `Canvas`, sem interface e sem arquivo. Nós: Camada, Mesclar, Ajuste, Separar, Juntar. Reproduz
  o quadro do §2.1 sem o desfoque.
  **Gate**: (a) pilha convertida em grafo compõe os mesmos bytes do `Renderer` atual, com 1 e N
  threads; (b) tempo por ladrilho da cadeia simples, antes e depois, na mesma máquina;
  (c) contadores do cache por nó num traço. **Daqui sai a decisão de continuar ou parar.**

- [ ] **N1 — Modelo no documento.** Grafo dentro do `Canvas`, com transação e desfazer para criar,
  remover, ligar e mudar parâmetro. Apêndice `DRAW_NODES_1` com round-trip. Conversão automática
  de documento antigo. Sem mudança visível para o usuário.
  **Gate**: round-trip preserva o grafo (I10); desfazer cobre toda operação (I2); arquivo antigo
  abre igual.

- [ ] **N2 — Compositor único sobre o grafo.** Avaliador com fusão de cadeia, cache por nó e
  sujeira; caminho antigo removido. Balde, conta-gotas, miniaturas, navegador e exportador leem do
  avaliador.
  **Gate**: GoldenReplay sem regenerar; mesmo hash com 1 e N threads; bench de traço e de mudança
  de opacidade igual ou melhor que antes (números); G6 = 1.

- [ ] **N3 — Primeiros nós no painel de camadas.** Camada de ajuste e máscara de camada editável,
  criadas e usadas pela lista, sem editor de nós. Entrega a F25 e o primeiro efeito não destrutivo.
  **Gate**: pintar abaixo de uma camada de ajuste custa o mesmo que pintar abaixo de uma camada
  comum (número).

- [ ] **N4 — Nó de vizinhança: desfoque.** Avaliação em níveis, margem de sujeira, política de
  atualização durante o traço.
  **Gate**: tempo por carimbo com desfoque acima da camada ativa, medido em raios pequeno e
  grande; determinismo entre threads; pico de memória dentro do teto.

- [ ] **N5 — Editor de nós.** Tela com caixas e fios, painel de parâmetros, item "grupo de nós" no
  painel de camadas. Separar e juntar canais ficam disponíveis aqui.
  **Gate**: o quadro do §2.1 é montado pela interface, salvo, reaberto e desfeito passo a passo.

- [ ] **N6 — Coop e formatos externos.** Mensagens de grafo, prova de bytes idênticos entre
  plataformas para cada nó, achatamento no `.sai2` com aviso. Até aqui, uma sala coop recusa
  documento cujo grafo não seja uma cadeia simples, com mensagem clara.
  **Gate**: sessão Linux + Wine com nós termina em canvas idênticos byte a byte.

---

## 9. Decisões em aberto

1. **Ordem em relação ao roadmap.** Fazer antes de F25/F38/F39 (elas nascem sobre o grafo) ou
   depois (são refeitas em parte)? Proposta: N0 agora, porque não muda o produto; o resto só
   depois de fechar a frente em andamento, pela regra de uma frente por vez.
2. **Arquivo antigo × grafo** (§6.1): aceitar a imagem diferente em versão antiga ou subir a
   versão do formato?
3. **Um tipo de fio ou dois** (§4.2): tudo RGBA (proposta) ou fio de canal único, mais leve e mais
   complexo?
4. **Pasta**: continua só multiplicando opacidade (compatível) ou passa a ser grupo composto à
   parte (mais correto, muda pixels de documentos existentes)? Proposta: compatível por padrão,
   grupo composto como opção por pasta.
5. **Desfoque durante o traço** (§5.4): atraso na atualização, aproximação de custo fixo, ou os
   dois?
6. **Coop**: quem pode editar um nó; e se os filtros não forem idênticos entre plataformas,
   reescrevê-los ou deixar nós de vizinhança fora do coop?
7. **Nó ativo**: no editor, clicar num nó Camada o torna a camada ativa do pincel? E clicar num
   nó que não é Camada?
8. **O quadro**: confirmar com o autor o que são PROF. e o ramo de cima (§2.1, itens 3 e 6).

---

## 10. Fora da primeira versão

- Nó de transformação vivo (a opção C da F39 continua adiada; aqui ela ganha lugar no modelo).
- Nós geradores (ruído, degradê, padrão).
- Grupos de nós reutilizáveis entre documentos.
- Expressões, animação e tempo.
- 16 bits por canal e composição em GPU.
- Efeitos em camada Linework além do que qualquer Camada recebe.
