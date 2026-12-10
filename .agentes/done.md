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
- Seleção ficou **fora** do desfazer (ver pendências no ROADMAP).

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

### F21b, F21c, F21d — Editor de pincel (primeira versão)
- Janela nova com parâmetros gerados do catálogo, busca e restaurar.
- Área de teste usando o `BrushEngine` real; ponta e textura desenháveis (com emenda sem costura).
- O que falta está no ROADMAP.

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
- **F23f**: varinha mágica com a mesma detecção e opções próprias.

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
