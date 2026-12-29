# A interface do DRAW

Um passeio rápido pela janela principal. A ideia é simples: a pintura fica no centro e o resto
fica à mão sem atrapalhar.

## A janela

| Região | O que tem |
|---|---|
| **Menus** | Arquivo, Editar (com as Preferências), Seleção, Camadas, Imagem, Filtros, Visualização, Conexão e Ajuda |
| **Barra rápida** (topo) | Novo, Abrir, Salvar, desfazer/refazer, zoom, giro, Espelho, Destacar, Suavização e Layout |
| **Abas** | Um documento por aba |
| **Centro** | A tela de pintura |
| **Esquerda** | Painéis **Ferramentas** e **Rascunho** |
| **Direita** | Painéis **Cor & Navegador** e **Camadas** |
| **Barra de status** | Tamanho do documento, memória, posição, pressão e zoom |

Os painéis são docks do Qt: dá para mover, soltar como janela ou esconder. A tecla **Tab** liga o
modo imersivo, que esconde tudo em volta da tela.

## Ferramentas

Uma tira de botões escolhe a categoria: navegação, mover, seleção, conta-gotas, caneta,
lápis/marcador, pincel, aerógrafo, mistura, borracha, balde e *Linework*. Ao lado ficam os pincéis
da categoria e as opções da ferramenta ativa.

- **Pincéis:** tamanho (com botões de tamanhos prontos), tamanho mínimo, densidade, dureza,
  espaçamento, mistura de cor e estabilizador (0 a 15 e S-1 a S-7).
- **Editor de pincel:** ponta, textura, sensores e área de teste. Também dá para importar pincéis
  `.abr`, `.gbr`, `.gih`, `.kpp` e `.bundle`.
- **Seleção:** retângulo, laço e varinha (Shift adiciona, Ctrl subtrai). Em **Propriedades
  [Seleção]**, **Expandir…**/**Encolher…** mexem na borda em 1–64 px, com a opção **Arredondar
  Canto.** A varinha detecta por padrão em **todas as visíveis**; em **Propriedades [Varinha]** dá
  para escolher **camada atual** ou **camadas de referência**.
- **Balde:** clique, arraste ou laço, com tolerância, fechamento de vãos e camada de referência.
- **Transformação** (Ctrl+T): escalar, girar e inclinar; Enter confirma, Esc cancela.
- ***Linework*:** traços vetoriais com nós editáveis, numa camada própria.

Também há gradiente, recorte, zoom, rotação, mão, desfoque, borrão (dedo) e linha binária.

## Cor, rascunho e navegador

O painel **Cor & Navegador** tem as abas **Roda** (com os sliders RGB e HSV embaixo), **Navegador**
(miniatura para se deslocar pela tela) e **Recentes** (cores usadas e paleta extraída de uma
imagem). O botão na aba **Recentes** a transforma num painel próprio, que você põe onde quiser. O painel **Rascunho** é um cantinho para misturar tinta.

## Camadas

Camadas normais, vetoriais (*Linework*) e pastas. Para cada uma há 15 modos de mesclagem,
opacidade, **Travar Alfa**, **Corte** (recorta na camada de baixo), **Referência** (para o balde),
**Cor** (efeito de cor da camada) e etiqueta colorida.

A **máscara** esconde sem apagar: clique com o direito na camada, **Máscara de Camada**. Pinte nela
de preto para esconder e de branco para mostrar; o que está escondido aparece em vermelho
(`Ctrl+Shift+M` oculta, `Ctrl+Alt+M` mostra só a máscara). Na miniatura da máscara, clique para
pintar nela ou na camada, `Shift`+clique para desativar e `Alt`+clique para ver só ela. Numa sala do Draw
Coop todos veem a máscara; ver em vermelho e onde pintar são de cada um.

## Vista

Zoom, giro e espelho **da vista** mudam só o que se vê, nunca os pixels; para girar ou espelhar o desenho, use
o menu **Imagem**.

O **clique direito no canvas** abre um menu em semicírculo em volta do cursor, virado para onde há espaço no
canvas: girar e espelhar a vista, voltá-la ao normal e trocar entre a ferramenta atual e a borracha. Vale a direção para onde se aponta; clicar no centro ou
apertar Esc fecha sem fazer nada. Com a vista girada ou espelhada, os botões **0°** e **Espelho** da barra
ficam acesos, e clicar neles desfaz.

Numa sala do Draw Coop, o painel **Sala** mostra quem está desenhando. Quem criou a sala tem um botão **⋯** ao
lado de cada nome: deixar a pessoa só assistindo, **expulsar** (ela pode voltar com o convite) ou **banir** (não
entra mais enquanto a sala estiver aberta, nem quem usa a mesma internet).

No menu **Visualização** também ficam a vista em preto e branco, a janela de **Referências** (quadro livre no estilo PureRef,
com várias imagens, zoom no cursor, cada imagem movida/redimensionada/girada e conta-gotas; aceita
PNG/JPG/BMP/WebP/GIF e extrai a imagem achatada de arquivos **.kra** e **.ora**) e **Destacar Canvas em Janela**.

## Atalhos úteis

| Atalho | Ação |
|---|---|
| Espaço ou botão do meio | Arrastar a vista |
| Roda do mouse / Ctrl + roda | Zoom / girar |
| Alt + clique | Pegar a cor |
| Shift + clique | Linha reta a partir do último ponto |
| `[` e `]` | Tamanho do pincel |
| B, P, E, G, I | Pincel, caneta, borracha, balde, conta-gotas |
| X / C | Trocar cores / cor transparente |
| H / Home | Espelhar / resetar a vista |
| Ctrl+Z / Ctrl+Y | Desfazer / refazer |
| Tab | Modo imersivo |

As **Preferências** (Ctrl+,) têm sete abas:

- **Geral**: idioma, cópia de recuperação automática, forma automática e atualizações.
- **Tela inicial**: o que abrir ao iniciar: nada, as opções de novo canvas, o canvas padrão (como
  hoje) ou o último trabalho (o desenho mais recente de "Abrir recente"; sem arquivo, cai no canvas
  padrão). "Nada" abre a janela sem documento, com um aviso no lugar do canvas.
- **Tema**: o editor de tema (ver [`THEME_SYSTEM.md`](THEME_SYSTEM.md)).
- **Painéis**: perfis de layout, o que fica visível e o canvas em janela separada.
- **Atalhos**: até três combinações por ação.
- **Caneta e teclas**: curva de pressão, botões da caneta e teclas modificadoras.
- **Desempenho**: memória e passos para desfazer, traço pesado e placa de vídeo.

O **Idioma** fica em Preferências → Geral: português ou inglês. Sem escolha, vale o do sistema. Vale ao abrir
o DRAW de novo.

## Arquivos

O formato nativo é o `.draw`. O DRAW também abre e salva `.sai2` (avisando o que o formato não
guarda), abre `.sai`, importa PNG, JPEG, BMP e WebP e exporta imagens.
