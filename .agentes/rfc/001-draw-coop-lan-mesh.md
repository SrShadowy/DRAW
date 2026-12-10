# RFC 001: Draw Coop — Pintura Colaborativa via LAN, Mesh, ZeroTier e Radmin

- **Status**: Aceita e entregue como **F14** (sub-fases C0–C4; ver [`done.md`](../done.md)). O texto
  abaixo é a proposta original; o contrato de fio atual está em `agents/16_coop_protocol_spec.md`
- **Data**: 2026-12-01
- **Escopo**: Modo cooperativo em tempo real (Host/Cliente) compatível com LAN local e VPNs mesh (`ZeroTier`, `Radmin VPN`, `Tailscale`, `Hamachi`)

---

## 1. Visão Geral

Quando esta RFC foi escrita, o **DRAW** era estritamente local (single-user), sem módulo de rede. Ela registra como adicionar um modo **Draw Coop** aproveitando o determinismo e a arquitetura modular do projeto.

### Por que funciona direto em ZeroTier / Radmin / Mesh / LAN?
Redes como **ZeroTier**, **Radmin VPN**, **Tailscale** ou redes **Mesh/LAN** criam uma interface de rede virtual com IPs privados na mesma sub-rede (ex.: `10.x.x.x`, `26.x.x.x`, `192.168.x.x`). Para o sistema operacional e para o DRAW, a comunicação é idêntica a uma rede local comum:

- **Zero servidor central**: um participante atua como **Host** abrindo uma porta (ex.: TCP/WebSocket `24680`), e os amigos (**Clientes**) conectam usando o **IP virtual do Host** + porta.
- **Sem port forwarding no roteador**: o túnel da VPN mesh cuida do roteamento P2P/relay.
- **Baixo consumo de banda**: trafegam-se eventos de entrada e, ao fim de cada commit, só os **tiles alterados comprimidos** — nunca frames de vídeo nem o documento inteiro a cada pincelada.

---

## 2. O que o DRAW já tem pronto que facilita o Coop

A base consolidada entre F0 e F8 já resolve os alicerces mais difíceis de um editor colaborativo:

| Capacidade existente | Onde está no código | Ganho para o Coop |
|---|---|---|
| Identidade estável de camada (`Layer::Id()`) | [`Program/src/core/layer.hpp`](../../Program/src/core/layer.hpp) / [`canvas.hpp`](../../Program/src/core/canvas.hpp) | Dois usuários criando/reordenando camadas não quebram referências por índice (Invariante I1). |
| Replay determinístico de traços (`StrokeSession` / `RecordedStroke`) | [`Program/src/brush/stroke_session.hpp`](../../Program/src/brush/stroke_session.hpp) | `BrushParams` + `Color32` + `target_layer_id` + `StrokePoint` formam o payload do traço. **Atenção (rev. 2026-12-01)**: o I8 garante o mesmo resultado só no **mesmo binário/plataforma**; entre Linux e Windows a libm difere no último bit e Smudge/WaterColor amplificam isso. Por isso o estado final vem do Host (§3.1). |
| Transações atômicas (`DocumentTransaction`) | [`Program/src/core/document_transaction.hpp`](../../Program/src/core/document_transaction.hpp) | Toda mutação de tile ou nó Linework tem fronteira clara de início/commit/rollback (Invariante I2). |
| Modelo vetorial compacto (`LineworkModel`) | [`Program/src/core/linework_model.hpp`](../../Program/src/core/linework_model.hpp) | Edições vetoriais (`Add`/`Remove`/`Replace`) têm payload mínimo. |
| Serialização `.draw` versionada (`DrawIO`) | [`Program/src/io/draw_io.hpp`](../../Program/src/io/draw_io.hpp) | Base pronta para gerar o snapshot inicial do documento ao entrar na sala. |
| Separação Engine / UI (`G3 = 0`) | [`Program/src/core/`](../../Program/src/core/) e [`ui/`](../../Program/src/ui/) | O motor segue C++20 puro sem Qt; a rede vive em `ui/` ou em um módulo dedicado de transporte. |

---

## 3. Arquitetura Recomendada: Host Autoritativo

Para evitar divergências de estado e facilitar a resolução de conflitos, o modelo mais simples e confiável é **Host Autoritativo** (um dos participantes hospeda a sessão):

1. **Host (Servidor + Cliente local)**:
   - Mantém o `Canvas` oficial e a sequência global (`seq_id`) dos comandos aceitos.
   - Escuta conexões TCP/WebSocket na interface escolhida (ou `0.0.0.0:<porta>`, cobrindo LAN física + ZeroTier + Radmin ao mesmo tempo).
   - Quando um cliente conecta, envia o **Snapshot Inicial** (arquivo `.draw` serializado em memória) + lista de participantes + `next_layer_id_`.
2. **Clientes (Peers)**:
   - Enviam intenções ao Host (`StrokeBegin`, `StrokeChunk`, `StrokeEnd`, `LayerCreate`, `LineworkOp`, `CursorMove`, etc.).
   - Podem exibir **predição local** opcional para o próprio traço ou aplicar diretamente ao confirmar pelo Host (em LAN/ZeroTier com ping de 10–60 ms, streaming de chunks com confirmação é muito fluido).
3. **Broadcast ordenado**:
   - O Host serializa a ordem oficial dos eventos e retransmite para todos os outros peers com `peer_id` e `seq_id`.

### 3.1. Modelo híbrido: entrada vai ao Host, estado vem do Host (decisão 2026-12-01)

Com participantes em **Linux e Windows misturados**, replay de entrada sozinho faria os canvas
divergirem em silêncio. Regra:

- **Traços**: o cliente pinta localmente (prévia instantânea) e envia o `RecordedStroke`. O Host
  aplica na ordem oficial, faz commit e difunde os **tiles finais comprimidos** (zlib), que
  **substituem** a prévia de todos — inclusive do autor.
- **Demais ferramentas** (balde, gradiente, transformar, filtros): o commit local já sabe os tiles
  tocados (`DocumentTransaction::captured_tiles_`); o cliente envia esse delta com a **versão base de
  cada tile** e o Host aceita por compare-and-swap (base desatualizada → recusa e ressincroniza).
- **Verificação**: checksum periódico por camada; divergência → ressincronização daquela camada.

---

## 4. Pontos Críticos e Cuidados com os Invariantes

Ao implementar o Coop no futuro, alguns detalhes do código atual precisam de adaptação explícita:

### 4.1. Fronteira Engine/UI (`G3 = 0`)
- [`Program/CMakeLists.txt`](../../Program/CMakeLists.txt) hoje linka `Qt6::Widgets`. O suporte a rede (`Qt6::Network` / `QTcpServer` / `QTcpSocket` ou `QWebSockets`) deve ficar **exclusivamente fora** de `core/`, `brush/`, `render/` e `io/`, mantendo o motor livre de `<Q*>`.

### 4.2. Traços Simultâneos (`BrushEngine` por `peer_id`)
- Hoje [`BrushEngine`](../../Program/src/brush/brush_engine.hpp) mantém estado interno de traço (`stabilizer_`, `interpolator_`, `smudge_accum_`, `picked_ink_color_`) e opera sobre `canvas.ActiveLayer()`.
- Para duas ou mais pessoas desenharem **ao mesmo tempo** (inclusive em camadas diferentes, sem alterar a camada ativa do usuário local):
  - Cada participante conectado precisa de sua própria instância de `BrushEngine` (ou contexto de traço por `peer_id`) no receptor.
  - O traço remoto deve receber explicitamente o `target_layer_id` (resolvido via `Canvas::FindLayerById`) em vez de depender de `Canvas::ActiveLayer()`.

### 4.3. Operações que não são `RecordedStroke`
- Ferramentas como `BucketTool`, `GradientTool`, `TransformTool`, `CropTool`, seleção e filtros (`BrightnessContrast`, `GaussianBlur`, `HueSaturation`) alteram muitos pixels de uma vez.
- Há duas estratégias limpas:
  - **Por comando determinístico** (ideal para `BucketTool`, `GradientTool`, `LineworkModel` e ações de camada).
  - **Por delta de tiles comprimidos** (via `ZLIB`, já linkado no projeto) para operações complexas como `TransformTool` ou filtros.

### 4.4. Conflito de `Layer::Id()` e Ordem de Camadas
- Criação de camada por cliente deve **requisitar ao Host** a alocação do `Layer::Id()`, garantindo que dois peers nunca gerem o mesmo ID ao mesmo tempo.

### 4.5. Undo / Redo Cooperativo
- O `HistoryManager` atual é linear para um único usuário. Em modo Coop:
  - **MVP seguro**: desabilitar Undo livre para clientes (ou permitir Undo apenas do último traço próprio se ninguém tiver pintado nos mesmos tiles depois; Host mantém o controle principal / snapshots periódicos).
  - **Evolução**: comandos etiquetados com `author_peer_id` e operações inversas isoladas por camada/área afetada.

---

## 5. A Parte Divertida (UX & Recursos Sociais)

Além de sincronizar pixels e vetores, o que torna desenhar junto realmente divertido:

- **Cursores ao vivo no canvas**: mostrar o ponteiro de cada amigo com **nome, cor do usuário e ícone da ferramenta atual** (ex.: lápis, borracha, balde), renderizado como overlay leve na viewport (`CanvasOverlayRenderer`), sem tocar no `Canvas`.
- **Indicador de camada ocupada**: pequeno badge/cor na lista de camadas mostrando em qual camada cada amigo está desenhando agora.
- **Modo "Seguir câmera" / "Espiar"**: clicar no nome de um participante na lista para pular o zoom/pan da sua viewport até onde ele está desenhando.
- **Sala rápida na UI**: menu/diálogo simples:
  - **Hospedar Sessão**: mostra automaticamente os IPs locais/VPN detectados na máquina (LAN, ZeroTier, Radmin) com botão de copiar `IP:Porta`, apelido e senha opcional da sala.
  - **Entrar em Sessão**: campo `IP:Porta`, apelido e senha.
- **Permissões simples de sala**: alternar participantes entre *Desenhar* e *Espectador* (ótimo para lives, aulas ou revisar arte juntos).

---

## 6. Fases Incrementais

O que cada sub-fase (C0–C4) entregou está na **F14** do [`done.md`](../done.md).

---

## 7. Como os Usuários Jogariam/Desenhariam Juntos (Fluxo Final)

1. Todos entram na mesma rede (**ZeroTier**, **Radmin VPN**, **Tailscale** ou mesmo Wi-Fi/LAN).
2. O **Host** abre seu desenho no DRAW → *Arquivo / Coop → Hospedar Sessão* → copia seu IP da rede virtual (ex.: `26.x.x.x:24680`).
3. Os **amigos** abrem o DRAW → *Coop → Entrar na Sessão* → colam `IP:Porta` e entram direto no mesmo canvas em segundos.
