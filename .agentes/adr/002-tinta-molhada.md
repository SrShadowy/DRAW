# ADR 002: Tinta molhada entre traços (F21h)

- **Status**: Aprovado pelo usuário (2026-12-11) e implementado. O que mudou em relação ao proposto
  está em §6; medições em `done.md` (F21h).
- **Data**: 2026-12-11
- **Fase**: F21h
- **Agentes**: `01-invariantes-dominio`, `02-transacao-undo`, `03-determinismo-replay`,
  `05-layout-cor-memoria`
- **Escopo decidido pelo usuário (2026-12-11)**: a tinta **fica molhada entre traços**. O traço
  seguinte mistura com a tinta ainda molhada, e a secagem é contada em traços ou feita por uma ação
  explícita, nunca pelo relógio. **Fora do escopo**: escorrer, difusão e relevo.

---

## 1. Contexto

As fases F21f e F21g já misturam e arrastam tinta durante o traço. Hoje toda a tela se comporta
como se estivesse "sempre molhada": o pincel com carga (`SmudgeMixPatch::Update`,
`UpdateDabInkDynamics`, as cerdas) pega a cor de qualquer pixel pela alfa dele, sem distinguir
tinta fresca de tinta seca. O que falta é **estado que persiste entre traços**: saber onde há
tinta molhada e quando ela seca.

O código atual impõe três restrições (levantadas em 2026-12-11):

1. **Arquivo `.draw`**: é um fluxo sequencial, com `DRAW_VERSION` comparado por igualdade e os 8 bits
   de flag da camada já ocupados. Os leitores atuais recusam uma cauda desconhecida depois das
   camadas (`ReadLineworkChunk` devolve `CorruptedData`). A única exceção é uma cauda que venha
   **depois** de um apêndice Linework válido, que é ignorada.
2. **Desfazer**: `DocumentTransaction::TouchTile` só captura `Layer::Grid()`. Nenhum plano extra
   por camada (nem a máscara) entra no histórico de traço. O precedente para dado não-pixel é o
   `LineworkChangeLog`, que é um item de histórico à parte.
3. **Coop**: o Host roda todos os traços e manda só os ladrilhos de cor (`Commit`/`CommitTile`). O
   cliente pré-visualiza o próprio traço na réplica. O protocolo exige versão igual (hoje v5). A
   entrada no documento usa `DrawIO::SaveToBuffer`, então o que o `.draw` guarda chega a quem entra.

---

## 2. Decisões

### 2.1 Onde mora a umidade

- Cada camada raster ganha um **segundo `SparseGrid` opcional, `WetGrid()`**, com ladrilhos
  `Color32` de 256 px, como a máscara.
- Cada célula guarda:
  - **alfa** = quanto de tinta molhada há no pixel (0–255; 0 = seco);
  - **r, g, b** = `dry_at`, um número de 24 bits que é o valor do relógio de secagem (§2.2) a
    partir do qual a célula conta como seca.
- **Por que `Color32` e não um ladrilho de 8 bits**: reaproveita sem código novo a captura do
  desfazer, a cópia-na-escrita dos snapshots, `PruneEmptyTiles` (alfa 0 = vazio, I4), a gravação
  em zlib do `.draw` e o `CommitTile` do coop. O custo é de 4 bytes por pixel, e **só onde há tinta
  molhada**. Um ladrilho de 8 bits seria um tipo novo em todas essas camadas.
- A umidade de uma célula num instante `agora` é:
  `úmida(agora) = alfa × clamp((dry_at − agora) / kWetFadeStrokes, 0, 1)`.
  Ela fica cheia até perto do fim, cai nos últimos `kWetFadeStrokes` traços (proposta: 4) e chega
  a zero em `dry_at`. **Secar não escreve nada**: é só o relógio andar.

### 2.2 O relógio de secagem

- O relógio é um **contador do documento, `wet_clock`**: +1 a cada traço de pincel confirmado em
  qualquer camada.
- Ele **não volta no desfazer**, como o `LineworkModel::next_id_` ("nunca recua"). Desfazer um traço
  devolve os ladrilhos de cor **e** de umidade daquele traço, mas não devolve o relógio. Por isso, ao
  refazer, a área volta "um traço mais seca".
- **I8** fica garantido: o relógio depende só da sequência de traços, não do tempo. O replay
  reproduz os mesmos valores.
- `dry_at` usa 24 bits, cerca de 16 milhões de traços. No limite, o relógio para de andar e a tinta
  passa a secar só pela ação explícita (§2.5).

### 2.3 Pincel

- Parâmetros novos no catálogo (JSON, editor e coop):
  - `wet_paint` (liga/desliga, padrão desligado);
  - `wet_strokes` (quantos traços a tinta leva para secar, 1–64);
  - `dry_pickup` (quanto o pincel ainda pega de tinta **seca**, 0–1, padrão 1).
- **Desligado = traço idêntico bit a bit** (GoldenReplay sem regenerar).
- **Depositar**: ligado, cada carimbo grava na célula `alfa = max(alfa, cobertura do carimbo)` e
  `dry_at = agora + wet_strokes`.
- **Pegar**: ligado, o peso do pixel de baixo é multiplicado por
  `dry_pickup + (1 − dry_pickup) × úmida(agora)/255` nos três pontos onde a cor é recolhida:
  - `SmudgeMixPatch::Update` (fino e grosso);
  - `UpdateDabInkDynamics`, que também cobre as cerdas;
  - `InitializeStrokeInk`.

  Com `dry_pickup = 1` nada muda. Com 0, só a tinta molhada é arrastada.
- O dedo (`SmudgeAccumulator`) fica como está nesta fase.

### 2.4 Desfazer (I2, I3)

- `DocumentTransaction` ganha a captura do primeiro toque também para `WetGrid()`, com um mapa
  paralelo. O `BrushEngine` registra os ladrilhos de umidade que tocou, ao lado de
  `stroke_old_tiles_`.
- `Commit()` empurra, por camada, um `HistoryItem` de pixels que passa a carregar também
  `old_wet_tiles`/`new_wet_tiles`. O `Rollback` restaura os dois planos.
- `HistoryItem::Bytes()` conta os ladrilhos de umidade como conta os de cor, para que o orçamento de
  512 MB continue valendo (I3).
- `Layer::Clone`/`CloneSharingTiles` e `CropCanvasData` copiam o plano. Duplicar, mesclar e a área
  de transferência herdam isso pelo `Clone`.

### 2.5 Ação "Secar camada" / "Secar tudo"

- Apaga o `WetGrid()` da camada (ou de todas) **dentro de uma transação**, então pode ser desfeita.
  Isso devolve a memória (I4).
- Ao salvar, os ladrilhos cuja tinta toda já secou (`dry_at ≤ agora` em todas as células) são
  descartados.

### 2.6 Arquivo (I10)

- Um apêndice novo, `DRAW_WET_1`, com cabeçalho de mágico, versão, `wet_clock`, contagem de
  camadas e total de bytes. Depois vem, por camada com umidade, o `LayerId` seguido dos ladrilhos no
  mesmo formato `WriteCompressedTileGrid`.
- **Compatibilidade com builds antigos**: o apêndice vai **depois** de um apêndice Linework. Quando
  não há camada Linework, grava-se um cabeçalho Linework vazio (`layer_count = 0`). Assim, o leitor
  atual para no Linework e ignora o resto: o documento abre sem a umidade (fica seco). Esse
  comportamento precisa de **teste com o leitor atual** antes do merge; se falhar, a alternativa é
  subir `DRAW_VERSION` (classe 4, pedir aprovação).
- Um arquivo sem o apêndice abre seco e com `wet_clock = 0`.
- O teto de entrada não confiável é o mesmo dos ladrilhos de cor (tamanho descomprimido fixo).

### 2.7 Coop

- **Protocolo v6**:
  - `StrokeBegin` leva os três parâmetros novos;
  - `Commit` leva o `wet_clock` do Host;
  - o `CommitTile` ganha um campo de plano (cor ou umidade).
- O Host continua sendo a autoridade: ele roda o traço e manda os dois planos.
- A réplica aplica os dois planos e adota o relógio do Host. O cliente pré-visualiza com a umidade
  da réplica, que é a mesma do Host depois do último commit.
- O desfazer próprio do coop (`UndoRecord`) passa a guardar os dois planos.
- Quem entra recebe a umidade pelo `.draw` do snapshot (§2.6) sem código extra.

### 2.8 Faixas em 8 bits

- A tinta é relida da tela em 8 bits a cada traço, e misturar várias vezes pode acumular faixas.
- **Medida antes de fechar a fase**: 50 passadas molhadas sobre um degradê. O teste conta os
  níveis distintos e o maior salto entre pixels vizinhos e compara com o mesmo traço sem
  `wet_paint`. Se piorar, a mistura molhada usa o mesmo dither da quantização (`DabDitherUnit`)
  que os carimbos já usam.

---

## 3. Gate de saída

- `wet_paint` desligado: GoldenReplay e `Bristles`/`SmudgeMix` bit a bit iguais.
- Ida e volta do `.draw` com umidade e relógio. Arquivo antigo abre seco. **Arquivo novo abre no
  leitor atual** (teste com o binário de antes do apêndice).
- Desfazer e refazer um traço molhado devolvem os dois planos. O orçamento conta os ladrilhos de
  umidade.
- Secar a camada pode ser desfeito e devolve a memória.
- Coop v6: o cliente vê o mesmo plano de umidade do Host depois do commit. Quem entra recebe a
  umidade.
- Medição: custo por carimbo com `wet_paint` em 64, 200 e 600 px (antes/depois) e a memória do
  plano num traço de 600 px.
- G3 = 0, G5 vazio, G7 sem crescimento sem justificativa.

## 4. Alternativas descartadas

- **Secar pelo relógio do sistema**: viola I8.
- **Decrementar a umidade de todas as células a cada traço**: escreveria O(área molhada) por traço
  e geraria entradas de desfazer para a tela inteira. O `dry_at` resolve sem escrita.
- **Contador do documento que volta no desfazer**: exigiria um item de histórico escalar novo (não
  há precedente) para ganhar só "refazer seca igual".
- **Ladrilho de 8 bits**: a memória cairia para 1/4, mas seria um tipo novo no desfazer, no
  arquivo, no coop e no snapshot. Fica para depois, se a medição de memória pedir.

## 5. Tamanho estimado

Motor (plano, parâmetros, depositar/pegar), transação e histórico, arquivo, coop v6, ação de
secar na interface, testes e medição. É a maior sub-fase da F21: várias entregas com build verde
entre elas, nesta ordem:

1. plano e transação;
2. motor;
3. arquivo;
4. coop;
5. interface.

## 6. Como ficou (desvios do proposto)

- **Relógio**: anda em `BrushEngine::EndStroke` (traço com carimbo), não na confirmação da tela.
  Assim o Host conta igual os próprios traços e os dos convidados, e o `Commit` leva o valor certo
  sem depender da ordem dos ganchos da UI. O depósito usa o relógio do começo do traço.
- **Pega com `dry_pickup = 1`** (o padrão): o plano nem é lido (a pega não depende da umidade). Só o
  depósito custa.
- **Arquivo**: apêndice com cabeçalho (mágico, versão, `wet_clock`, contagem) e, por camada,
  `LayerId` + contagem de ladrilhos; sem total de bytes. Versão desconhecida ou cauda estranha:
  abre seco (a umidade é passageira). `LayerId` que não existe: os ladrilhos são lidos e
  descartados. Nada molhado: nenhum apêndice (arquivo byte a byte o de antes). O codificador de
  ladrilho saiu de `draw_io.cpp` para `draw_io_tiles.cpp`. **Leitor antigo testado**: o
  `draw_io.cpp` do HEAD de antes abriu os arquivos novos (com e sem Linework), seco.
- **Coop v6**: `CommitTile` leva **sempre** o ladrilho de umidade do Host junto do de cor (não um
  campo de "qual plano"). O convidado não grava umidade nem anda o relógio
  (`BrushEngine::SetWetStateFromHost`): a prévia não teria como desfazê-los, e o commit traz os do
  Host.
- **Desfazer no coop não devolve a umidade** (o `UndoRecord` guarda só a cor). Levar a umidade do
  Host até o `UndoRecord` exigiria mudar a interface `EndLocalStroke` da sessão. A regra ficou
  uniforme: no coop, desfazer e refazer deixam o plano como está, e todos os pares concordam
  (cada commit leva o ladrilho de umidade do Host). Fora do coop o desfazer devolve os dois planos.
- **Secar camada / tudo**: no menu de contexto da camada; desligado dentro de sala (a umidade é do
  Host e não tem mensagem própria).
- **Mover camada** também leva o plano (`MoveTool`), além do recorte.

