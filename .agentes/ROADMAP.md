# ROADMAP — o que falta no DRAW

> Só a lista. Explicação, decisões e gate de cada item: [`ROADMAP_DETALHES.md`](ROADMAP_DETALHES.md)
> (ler antes de começar). O que já foi feito: [`done.md`](done.md).
> Só entra o que é para programar: o que falta conferir com gente aparece no uso (decisão de 2026-12-29).
>
> Tamanho: **P** pequeno, **M** médio, **G** grande.

## 1. Recursos novos

- [ ] Texto no canvas (F56, G)
- [ ] Camadas de ajuste: matiz, brilho, curvas (F32, G)
- [ ] Modo sem costura, para texturas e estampas (F57, G)
- [ ] Exportar SVG (F42d, M)
- [ ] Importar pincel `.sut` do Clip Studio (G)

## 2. Melhorar o que já existe

**Pincéis, texturas e referências**
- [x] Biblioteca de texturas e de paletas com nome (F40d)
- [x] Biblioteca de imagens de referência (F40e)
- [x] Janela de referências nova: quadros em abas, puxadores, desfazer, presa no canto (F69, parte 1)
- [x] Referências na mesa: soltas em volta do desenho, ponto ligado ao desenho, Detalhe, notas, espelhar/P&B/recortar (F69, parte 2)
- [x] Exportar a biblioteca inteira (F40f)

**Réguas e simetria**
- [ ] Gravação de replay com simetria (F41e, F41f)

**Outros**
- [ ] Reamostrador próprio no Ctrl+T, sem depender do Qt (F58, M)
- [ ] Traço que não atravessa as linhas (F65): pronto em todos os pincéis, também na placa de vídeo; falta o que o uso pedir
- [x] PSD: abrir e gravar PSB, gravar 16 bits, contorno como efeito do Photoshop (F24)

**Interface em inglês** (feita; guia: `Program/resources/i18n/README.md`)
- [ ] Alguém que fale inglês perfeitamente revisar os textos
- [x] Conferir a troca de idioma no Windows

**Interfaces por zonas** (F67, G; desligado de fábrica; escolhe em Preferências → Interface)
- [x] Escolher a interface dentro do programa e lembrar da escolha
- [x] Painéis móveis: arrastar, juntar em abas, soltar, várias peças numa janelinha, tamanhos lembrados
- [x] Clássico igual ao de hoje em tudo (testado pelo usuário em 2026-12-31)
- [x] Clássico já marcado para quem abre o DRAW pela primeira vez (quem já usa fica como está)
- [x] Temas novos (DRAW escuro e DRAW claro) e troca com o programa aberto, em todos os painéis
- [x] Tema próprio de cada interface (Preferências → Interface, "Usar também as cores da interface"; desligado de fábrica)
- [x] Tela de boas-vindas na primeira vez: idioma, claro/escuro, interface, Sumi
- [x] Barra do Estúdio com estabilizador, pincel em uso (com a janelinha de trocar) e favoritos à mão; colunas soltas com altura ajustável
- [x] Novo Canvas com a folha desenhada; setas de volta nas listas e campos de número (temas DRAW)
- [x] Alfinete para prender e soltar gavetas e barras; estabilizador também no Essencial e no Imersivo
- [x] Barra que muda com a ferramenta: seleção, balde, formas, régua, liquify e Linework com as opções deles
- [x] Camadas mais limpa (travas em botões, contorno em menu, cadeado na linha) e cores recentes embaixo da roda
- [x] Gaveta de pincéis com o traço de cada um e tamanhos prontos; abas da Cor num trilho só
- [x] Trocar a ordem das abas puxando (caixas, janela separada e Cor) e devolver Navegador e Recentes para dentro da Cor
- [x] Favoritos embaixo das ferramentas nas zonas (com as teclas deles) e a ponta do pincel nos tamanhos prontos
- [x] Retoques: + ao lado das abas, botão claro/escuro, frase do estabilizador, Pressão/Simetria/Guia na barra, Ctrl+Alt+Home volta à Clássico
- [x] Menu com aparência mais comercial nos temas DRAW (o Soft Graphite fica como sempre foi)
- [x] Criador de interface dentro do DRAW (`DRAW --criador`, aberto pelas Preferências ou pelo botão Interface)

## 3. Draw Coop

- [x] Entender a despedida em texto do servidor de salas, sem esperar 20 s pelo fim (F66)
- [ ] Salas online: medir atraso e tráfego, denunciar sala (F66)
- [ ] Mostrar na hora o Ctrl+Z do convidado, sem esperar a resposta (F14, se fizer falta)
- [ ] Desfazer estrutura de camadas e Linework na sala (F14)
- [x] Mandar só a diferença em balde, mover, filtros e colar (F14)
- [x] Mover a camada ou a pasta inteira na sala como comando, sem mandar os pixels (F14)
- [ ] Limpar a fila do convidado para o anfitrião (F14)
- [ ] Recortar o canvas e desfazer o redimensionamento na sala (F44, se fizer falta)
- [ ] Liquify com sessão longa na sala (F22e, se fizer falta)
- [ ] Teste que force a retomada antes de o anfitrião notar a queda

## 4. Desempenho

- [ ] Óleo Real de 5000 px sem placa de vídeo: ainda trava; na placa, não (~9% mais rápido em 2026-12-24)
- [ ] Óleo Real médio: absorção da tinta
- [ ] Pincelada em segundo plano: teto de memória, cancelar, e valer com máscara, simetria, régua e sala (continua desligada de fábrica)
- [ ] Borda esfumada: contas que ainda são por pixel
- [ ] Mover 3 camadas cheias de 4096² (~30 ms por quadro)
- [ ] Criar ladrilho novo e compor gastando menos memória
- [ ] Placa de vídeo: Fita e Cerdas, simetria e sala (F64)
- [ ] Placa de vídeo: compor ladrilhos nela (F64c, prioridade baixa)
- [ ] Medir: memória do gesto em várias camadas (F39), dedo sobre área vazia (F20), evento do liquify na janela (F22)

## 5. Esperando sua decisão

Nada no momento.

## 6. Guardado para depois

- Plugins (F61): ainda é só uma ideia para o futuro; o usuário não sabe bem como produzi-los (2026-12-29)
- Dispositivos locais como participantes, sem sala (F68): ideia de 2026-12-31, ainda não esclarecida; detalhes em `ROADMAP_DETALHES.md`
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
