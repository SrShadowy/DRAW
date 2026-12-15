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
| [x] F24 | **PSD** (abrir e salvar; a exportação entra na F42e) | Camadas, pastas, modos de mesclagem, opacidade e clipping | Motor sem Qt; arquivo recebido é entrada não confiável; round-trip testado (I10); declarar o que se perde |
| [ ] F25 | **Máscara de camada** (primeira versão, em estado inicial; ver abaixo) | Esconder e revelar sem apagar pixels | Um compositor só (I6); desfazer (I2), `.draw` versionado (I10), coop |
| [x] F27 | **Simetria** (ver F41e) | Espelho vertical, horizontal e radial ao desenhar | Um passo de desfazer por traço; mesmo resultado no replay e no coop (I8) |
| [x] F31 | **Réguas de perspectiva** (ver F41c) | Guias de 1, 2 e 3 pontos que prendem o traço | O ajuste acontece antes do motor de pincel (I8) |
| [ ] F32 | **Camadas de ajuste** | Matiz/saturação, brilho e curvas sem alterar os pixels | Mexe no compositor: medir antes e depois; `.draw` versionado (I10) |
| [ ] F34 | **Organizar pincéis e favoritos** (primeiro passo da F40) | Arrastar pincel para outra sub-ferramenta; ícone de identificação; favorito na barra de ferramentas; nome inteiro na paleta | Só UI e preferências: não muda pixels (I8) nem o coop. Ver seção abaixo |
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
- **F34 em parte** (pela F40): ver o estado em cada sub-fase abaixo.

### F34 — Organizar pincéis e favoritos [EM ANDAMENTO — parte entregue pela F40]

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
- [ ] **F34a — Mover para outra sub-ferramenta.**
  - *Estado (2026-12-12):* o campo existe (`BrushPreset::tool_category`) e o editor de pincel tem
    a lista "Sub-ferramenta" (`comboToolCategory`). **Falta arrastar**: soltar a célula sobre um
    ícone da barra e reordenar dentro da sub-ferramenta (não há arraste em `ui/brush/` nem em
    `ui/tool_panels/`).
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

## F38 — Visibilidade em grupos aninhados [ENTREGUE em 2026-12-13 — falta conferir no Wine e no coop]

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
- [x] **F38a — Visibilidade efetiva em `core/`.** Helper puro (sem Qt) que caminha
  `ParentFolderId()` até a raiz e considera `IsVisible()` de todos os ancestrais; opacidade
  efetiva = produto das opacidades da cadeia (decisão registrar se isso muda o desenho atual, que
  multiplica só um nível). Conjunto visitado/limite de profundidade para não travar em ciclos.
  Resolver fora de laço de pixel (G1/G1c).
- [x] **F38b — Aplicar no compositor e no canvas.** `ResolveTileLayers` e
  `CollectVisibleActiveTiles` passam a usar o helper; invalidar o cache de ladrilhos quando um
  grupo muda de visibilidade, para o resultado aparecer na hora.
- [x] **F38c — Coop e arquivo.** Nenhum campo novo: `.draw`/`.sai2` e as mensagens do coop seguem
  iguais — visibilidade efetiva é derivada da árvore, não transmitida.

**Entregue em 2026-12-13:**
- `core/layer_tree.*`: `ResolveEffectiveLayerState` sobe por `ParentFolderId()` até a raiz, com teto
  de `kMaxFolderDepth` e sem repetir pasta (um ciclo não trava e cada pasta conta uma vez).
- Usado em `Renderer::ResolveTileLayers` (resolvido uma vez por camada, fora do laço de pixel),
  em `CollectVisibleActiveTiles` e em `Canvas::SampleCompositedPixel` (o conta-gotas ignorava
  grupos por inteiro).
- **Decisão registrada: a opacidade passou a ser o produto da cadeia inteira.** Antes só a
  pasta-mãe direta contava. Com um nível só o resultado é o mesmo, bit a bit; com grupo dentro de
  grupo e opacidade abaixo de 100% no de cima, a imagem muda (fica como a árvore diz).
- Nenhum campo novo no `.draw`, no `.sai2` nem no coop: é derivado da árvore.
- Testes: `LayerTree` (compositor, conta-gotas, ciclo) e `GroupGesturesUi` [1] (tela). CTest 104/104.
- **Não conferido:** Windows/Wine e uma sessão de coop com grupo aninhado. Pintar numa camada
  dentro de um grupo oculto continua permitido (as ferramentas olham só o olho da própria camada).

**Gate de saída:**
- Árvore A → B → C: ocultar A esconde A, B e C no canvas; mostrar A devolve exatamente os mesmos
  pixels (hash ladrilho a ladrilho, `tests/canvas_pixel_hash.hpp`).
- Ciclo artificial entre pastas não trava e mantém o comportamento atual.
- Undo/Redo do olho do grupo volta tudo num passo (I2/I3); nos dois lados do coop o canvas
  termina igual.
- GoldenReplay sem regenerar; G1/G1c/G2/G3/G3b/G4 vazios, G5 vazio, G6 = 1, G7 sem crescimento.
- Windows/Wine: mesmo resultado do compositor.

---

## F39 — Mover e transformar grupo / várias camadas selecionadas [EM ANDAMENTO — F39a, F39b e F39c entregues em 2026-12-13; falta a F39d (coop)]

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
- **Coop (F39d) não feito**: numa sala vale só a camada ativa, como antes.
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
  - *Limites declarados:* (1) **em sala do Draw Coop a simetria não vale** (o anfitrião refaz só o
    traço original): avisa e pinta só o original — fica para a F41f; (2) **a gravação de replay
    guarda só o traço original** — o replay precisa saber que o traço era simétrico, também F41f;
    por isso a caixa segue aberta; (3) com cópias não há forma automática (F26) nem a reta com
    Shift é copiada; (4) a ponta do pincel é girada, não espelhada como imagem: ponta assimétrica
    não sai refletida de verdade; (5) variação de cor por traço e espalhamento são sorteados por
    cópia (a semente vem do primeiro ponto), então não saem idênticos entre as cópias; (6) o centro
    volta ao meio da folha ao trocar de documento e não é salvo.
- [ ] **F41f — Coop e persistência.** Simetria e encaixe viajam como parâmetros do traço (versão
  nova do fio se o formato mudar); guias/board são locais (não entram no `.draw`). Nos dois lados o
  traço termina com os mesmos pixels.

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

## F42 — Exportação sem drama [PLANEJADA]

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
- [ ] **F42a — PNG com transparência de verdade.** Checkbox "fundo transparente" (desliga o papel),
  prévia com xadrez e memória da última escolha; escala/DPI. Gate: alfa do PNG comparado pixel a
  pixel com o compositor sem papel; papel ligado = pixels de hoje.
- [ ] **F42b — Exportar camada por camada.** Um arquivo por camada (nome, pasta, numeração estável
  por `Layer::Id()`), com opacidade e máscara; escolher visíveis, todas ou selecionadas. Declarar o
  que se perde (modos de mesclagem fora do app, grupos, clipping) e como pastas viram prefixo. Gate:
  a soma das camadas exportadas recompõe o PNG achatado (hash por ladrilho,
  `tests/canvas_pixel_hash.hpp`); nenhum pixel do documento muda.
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

**Decisões em aberto (responder antes da F42a):**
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

## F46 — Abrir documentos `.kra` do Krita [ENTREGUE em parte — falta o aviso do que não abre]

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
| [ ] F51 | **Girar e espelhar o documento** | M | Girar 90°/180° e espelhar a imagem inteira (não a vista) | Um passo de desfazer (I2/I3); máscara, umidade, Linework e seleção juntos; coop |
| [x] F52 | **Mesclar visíveis e achatar imagem** | P/M | Juntar as camadas visíveis, ou todas, numa só | Mesmo resultado do compositor (I6); um passo de desfazer; coop |
| [ ] F53 | **Preenchimento por laço** | M | Desenhar uma forma à mão que já sai preenchida | Um passo de desfazer; borda com ou sem antisserrilhado declarada |
| [ ] F54 | **Formas** (retângulo, elipse, linha) | M | Arrastar para desenhar a forma com o pincel ativo | Passa pelo motor de pincel (I8), sem segundo rasterizador |
| [ ] F55 | **Presets de degradê** | P/M | Guardar e escolher degradês; mais de duas cores | Formato versionado; padrão = degradê de hoje |
| [ ] F56 | **Texto** | G | Escrever no canvas com as fontes do sistema | Fonte é do sistema: o mesmo texto pode sair diferente em outra máquina e no Wine |
| [ ] F57 | **Modo sem costura** (padrão repetido) | G | Pintar numa folha que se repete, para texturas e estampas | Mexe no carimbo do motor: goldens e medição |
| [x] F60 | **Painéis do pincel separados** | M | Estabilizador, Básico e Mais em painéis próprios; ícones numa barra | Entregue em 2026-12-15 |
| [ ] F58 | **Reamostrador próprio para o Ctrl+T** | M | Escalar/girar/distorcer sem depender do `QImage` | Muda os pixels do Ctrl+T de hoje (classe 3): antes/depois declarados |

### F49 — Curva de pressão global da caneta [ENTREGUE em 2026-12-14]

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

### F50 — Abrir recente [ENTREGUE em 2026-12-13]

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

### F51 — Girar e espelhar o documento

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

### F52 — Mesclar visíveis e achatar imagem [ENTREGUE em 2026-12-13 — falta o coop]

**Entregue:** `MergeLayers` (`render/layer_merge.*`) e os itens "Mesclar Visíveis" e "Achatar
Imagem" no menu Camadas (atalhos editáveis `layer.merge_visible` e `layer.flatten`, sem tecla de
fábrica). As camadas à mostra são compostas por `Renderer::ComposeTileStraight` (sem segundo
compositor) numa camada raster nova, no topo da pilha; as de origem e as pastas que a operação
esvaziou saem. Um passo de desfazer (`HistoryManager::BeginBatch/EndBatch`) devolve a pilha inteira.
**Decidido:** em Mesclar visíveis as camadas ocultas ficam onde estavam; em Achatar elas são
descartadas e sobra uma camada só. Linework vira pixels. A camada nova é sempre uma camada nova
(não a ativa), sem tinta molhada. O papel não entra: a camada continua com transparência.
**Limite declarado:** numa sala do Draw Coop os dois itens avisam e não executam.
Testes `LayerMerge` (mesma imagem antes e depois, com Multiplicar, recorte e grupo com opacidade)
e `GroupGesturesUi` [7] (itens de menu na janela real).

**Ponto de partida:** só existe "Mesclar abaixo" (`Canvas::MergeLayerDown`,
`HistoryManager::RecordMergeDown`, `actionMesclarAbaixo`).

**Entrega:** "Mesclar visíveis" (numa camada nova ou na ativa) e "Achatar imagem". **Gate:** a
camada resultante tem os mesmos pixels que o `Renderer` mostra para aquele conjunto (hash contra a
composição; sem segundo compositor, I6); modos de mesclagem, opacidade, clipping e grupos entram
no resultado; um passo de desfazer devolve todas as camadas; coop. **Decidir antes:** o que fazer
com camadas ocultas (descartar ou manter) e com Linework (vira raster).

### F53 — Preenchimento por laço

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

- [ ] **Importar brush** (`.sut`, Clip Studio) — peso G. O `.sut` é um arquivo SQLite (tabelas de
  parâmetros + ponta PNG embutida): exige ler SQLite (dependência nova, também no build Windows) e
  mapear parâmetros sem documentação aberta.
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
- [ ] **F12**: atalhos fixos do canvas fora do registry; dicas de tecla da faixa de ferramentas fixas.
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
- [ ] **Mistura de cor**: o dedo pigmento ainda custa ~1,8× o Normal. Próximo: `DecodeMix` em lote
  (SIMD), bit a bit. **Tentativa recusada em 2026-12-09**: memo exato de `DecodeMix` teve ~28% de
  acerto, e o custo de montar a chave comeu o ganho.
- [ ] **Dedo gigante lento**: a memória foi resolvida, mas um traço curto de 5000 px levava 7–40 s na
  última medição.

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

**O que sobra** (o `huge` está em ~24 ms de carimbo + 12 ms de composição por evento, ainda longe
dos 5 a 8 ms):
- [ ] **Borda esfumada, resto**: sobra por pixel uma divisão, a consulta da queda radial e o hash
  do dither, todos escalares. Candidato: dois pixels por vez (mesmos bytes, laço bem mais
  delicado) ou ponto fixo (muda pixels: classe 4, goldens com auditoria). Medir antes onde está o
  tempo: o perfil desta rodada é anterior ao SSE2.
- [x] **Composição**: ver a terceira rodada, abaixo.
- [ ] **Alocação de ladrilho**: 256 KB via `aligned_alloc` + `memset` a cada ladrilho novo.
  Candidato: reserva de ladrilhos reaproveitados.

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
- [ ] O ramo `!from_suspended` (a retomada chega antes de o Host notar a queda) não tem teste que
  o force: no Linux ele não acontece sozinho, no Windows acontecia por acaso neste teste.

**O que sobra na composição** (`huge` em ~10 ms por evento):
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

## F60 — Painéis do pincel separados [ENTREGUE em 2026-12-15]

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

