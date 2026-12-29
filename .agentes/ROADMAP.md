# ROADMAP — o que falta no DRAW

> Só a lista. Explicação, decisões e gate de cada item: [`ROADMAP_DETALHES.md`](ROADMAP_DETALHES.md)
> (ler antes de começar). O que já foi feito: [`done.md`](done.md).
>
> Tamanho: **P** pequeno, **M** médio, **G** grande.

## 1. Conferir em máquina de verdade

Já está programado; falta alguém usar e dizer se está bom. O que já foi testado à mão está em
[`done.md`](done.md), "Testado à mão".

**No Windows, com mesa digitalizadora**
- [ ] Toque da mão não pinta (Windows Ink, F45)
- [ ] Cursor que demora a aparecer ao trocar de painel (F45, causa não confirmada acredito ser o windows ink)
- [ ] Pressão com o Windows Ink desligado (WinTab, F59)
- [ ] Botões da caneta Huion H430P (F48)
- [ ] Óleo Real gigante com placa NVIDIA: soltar a caneta sem travadinha, e pedir um log novo (F64)
- [ ] Convidado que cai enquanto recebe o canvas: ver se sai da sala logo ou só depois de 2 minutos (F44)

**No Linux com placa NVIDIA**
- [ ] Tela e pincel pela placa (F64)

**Draw Coop entre duas máquinas**
- [ ] Máscara (F25)
- [ ] Simetria com caneta inclinada, um lado Linux e o outro Windows (F41f)
- [ ] Pasta dentro de pasta: ocultar e desfazer (F38)
- [ ] Sala online longa entre duas internets, com um dos lados no Windows (F66)
- [ ] Expulsar e banir com outra pessoa de verdade na sala (F66)

**Pacotes, na próxima beta**
- [ ] AppImage entrando numa sala online num Linux sem OpenSSL 3 (F66)

## 2. Recursos novos

- [ ] Texto no canvas (F56, G)
- [ ] Camadas de ajuste: matiz, brilho, curvas (F32, G)
- [ ] Modo sem costura, para texturas e estampas (F57, G)
- [ ] Exportar PDF (F42c, M)
- [ ] Exportar SVG (F42d, M)
- [ ] Plugins: pacote de recursos, depois filtros por script (F61, G)
- [ ] Importar pincel `.sut` do Clip Studio (G)

## 3. Melhorar o que já existe

**Pincéis, texturas e referências**
- [ ] Biblioteca de texturas e de paletas com nome (F40d)
- [ ] Biblioteca de imagens de referência (F40e)
- [ ] Exportar a biblioteca inteira (F40f)

**Réguas e simetria**
- [ ] Régua em elipse e em curva (F41d)
- [ ] Várias réguas ao mesmo tempo (F41g)
- [ ] Gravação de replay com simetria (F41e, F41f)

**Máscara (F25)**
- [ ] Máscara em Linework
- [ ] Forma automática e balde de borda suave pintando na máscara
- [ ] Roda de cores em cinza ao pintar na máscara

**Linework (F8)**
- [ ] Cortar em qualquer ponto do traço, não só entre dois nós
- [ ] Manter a ordem de pintura do segundo pedaço ao cortar

**Outros**
- [ ] Reamostrador próprio no Ctrl+T, sem depender do Qt (F58, M)
- [ ] Forma automática: aplicar e ajustar o tamanho sem soltar a caneta (F26b, M)
- [ ] Borracha que não apaga dentro de áreas fechadas por linhas (F65, M, ideia inicial)
- [ ] Forma automática (F26) com o canto limpo da ferramenta Formas (muda os pixels dela)
- [ ] Atalhos do canvas que ainda são fixos (F12; a tecla da Mão já se escolhe em Preferências → Caneta e teclas)
- [ ] Extras dos favoritos: ícone desenhado à mão e atalhos "Favorito 1..N" (F34)
- [ ] PSD: abrir PSB, gravar 16 bits e efeitos (F24)
- [ ] `.sai2`: gravar a máscara (F25)

**Interface em inglês** (feita; guia: `Program/resources/i18n/README.md`)
- [ ] Alguém que fale inglês perfeitamente revisar os textos
- [x] Conferir a troca de idioma no Windows

## 4. Draw Coop

- [ ] Salas online: medir atraso e tráfego, denunciar sala (F66)
- [ ] Desfazer estrutura de camadas e Linework na sala (F14)
- [ ] Mandar só a diferença em balde, mover, filtros e colar (F14)
- [ ] Limpar a fila do convidado para o anfitrião (F14)
- [ ] Traço pesado de convidado sem travar a janela do anfitrião
- [ ] Fila de traço pesado também dentro da sala
- [ ] Recortar o canvas e desfazer o redimensionamento na sala (F44, se fizer falta)
- [ ] Liquify com sessão longa na sala (F22e, se fizer falta)
- [ ] Teste que force a retomada antes de o anfitrião notar a queda

## 5. Desempenho

- [ ] Óleo Real de 5000 px: ainda trava (~9% mais rápido em 2026-12-24)
- [ ] Óleo Real médio: absorção da tinta
- [ ] Borda esfumada: contas que ainda são por pixel
- [ ] Mover 3 camadas cheias de 4096² (~30 ms por quadro)
- [ ] Criar ladrilho novo e compor gastando menos memória
- [ ] Placa de vídeo: Fita e Cerdas, simetria e sala (F64)
- [ ] Placa de vídeo: compor ladrilhos nela (F64c, prioridade baixa)
- [ ] Medir: memória do gesto em várias camadas (F39), dedo sobre área vazia (F20), evento do liquify na janela (F22)

## 6. Esperando sua decisão

- [ ] Pincelada em segundo plano (experimental): seguir ou largar?
- [ ] Forma automática com pincel gigante: fatiar ou não oferecer?
- [ ] Quadro de referências: janela própria, painel ou aba? (F41a)
- [ ] Réguas: uma configuração por documento ou para o programa todo? (F41)
- [ ] Plugins: script, biblioteca nativa ou os dois? (F61)
- [ ] Liquify: meta de 8 ms por movimento serve? (F22)

## 7. Guardado para depois

- Timelapse (F33 e vai ficar aqui até um futuro bem futuroso)
- Transformação que não altera os pixels, como o Smart Object
- Escala da imagem inteira, além do tamanho do canvas (F44e)

**Fora do plano:** mais filtros, ORA, 16 bits por canal, chunks vetoriais do `.sai2`, desfazer
livre de vários participantes na sala.

## Regras

- Uma frente por vez, com os testes passando entre elas.
- Olhar a memória antes de build ou teste pesado e deixar pelo menos 1 GB livre. Se faltar, parar e avisar.
- Sem medir antes e depois, não existe "mais rápido".
- Hashes de referência dos pincéis só se regeneram com causa e medição registradas em `done.md`.
- `ToolId` e o layout salvo só crescem no fim; arquivo antigo continua abrindo.
