# 16 — Protocolo do Draw Coop (rede LAN / VPN mesh)

## 1. Propósito

Contrato de fio do modo cooperativo (proposta em `.agentes/rfc/001-draw-coop-lan-mesh.md`).
**Objetivo**: N participantes (Linux e Windows misturados) terminam com **canvas idênticos byte a
byte**, com latência de LAN/VPN, sem servidor central e sem que um pacote malformado derrube ou
corrompa ninguém.

**Base medida (F14/C0, 2026-12-01)**: com `-ffp-contract=off` no motor, gcc/clang/MinGW produzem
pixels idênticos nas 17 sessões do medidor. A prévia local tende a ser igual ao resultado do Host,
mas **o estado oficial é sempre o do Host** (Wine ≠ Windows real; divergências acumulam).

---

## 2. Princípios (Matriz de Decisão)

| Situação | Decisão | Justificativa |
|---|---|---|
| Topologia | **Estrela**: Host (peer 0) é sequenciador e verdade; clientes só falam com ele | Uma ordem global, sem consenso distribuído. |
| Transporte | **TCP** (`TcpTransport`/`TcpListener` em `src/net/`), porta padrão **24680**. A conexão só conhece `CoopTransport`, um fio de bytes. Sala online: os mesmos bytes por WebSocket, pelo servidor de salas (`RoomTransport`/`RoomListener`) | Entrega ordenada; funciona igual em LAN, Tailscale, ZeroTier, Radmin. |
| Mutação | **Entrada vai ao Host, estado vem do Host** | Autor também recebe e aplica o resultado oficial. |
| O próprio Host pinta | Passa pelo **mesmo sequenciador** que os clientes | Um caminho só de aplicação. |
| Estado por usuário | Camada ativa, seleção, viewport, ferramenta e **histórico local** **não** são replicados | São do usuário, não do documento (I7). |
| Endianness | **Little-endian explícito**, campo a campo; nunca `memcpy` de struct | Portável entre compiladores. |
| Números | Inteiros com largura fixa; reais em IEEE-754 binary64; strings UTF-8 com prefixo `u16` | Sem ambiguidade de plataforma. |
| Entrada não confiável | Quadro malformado/fora de limite → **desconecta o peer**, nada é aplicado pela metade | Segurança em rede aberta. |
| Versão | v1 exige **versão de protocolo igual**; diferente → `REJECT(version)` | Simplicidade; negociação fica para v2. |
| Versão do app | `HELLO.app_version` deve bater **exatamente** com `kCoopAppVersion`; diferente → `REJECT(VersionMismatch)` | Evita dois builds diferentes na mesma sala (P2 item 9). Vale também fora da UI: `HostConfig`/`ClientConfig` já trazem o default. |

---

## 3. Quadro (framing)

Cabeçalho fixo de **12 bytes**, seguido de `payload_len` bytes:

| Campo | Tipo | Valor |
|---|---|---|
| `magic` | `u32` | `0x504F4344` (`"DCOP"`) |
| `version` | `u16` | `18` (`kProtocolVersion`; a lista de cada versão está em `net/coop_protocol.hpp`) |
| `type` | `u16` | tabela §5 |
| `payload_len` | `u32` | `≤ kMaxFramePayload` |

Limites (constantes nomeadas em `src/net/coop_protocol.hpp`):
`kMaxFramePayload = 1 MiB` · `kMaxPeers = 8` · `kMaxNickBytes = 32` · `kMaxPointsPerFrame = 4096` ·
handshake `10 s` · `PING` a cada `5 s` · sem tráfego por `15 s` → desconecta.

Payload grande (snapshot, commit com muitos tiles) é **sempre fatiado** em quadros ≤ 1 MiB; nunca
se aumenta o limite.

---

## 4. Ciclo de Vida

1. **Handshake** (protocolo 15) — os dois lados provam a senha com o CPace (`CPACE-X25519-SHA512`,
   draft-irtf-cfrg-cpace; `net/coop_auth.hpp`):
   `HELLO{app_version, client_nonce[16], parcela[32]}` → `CHALLENGE{parcela[32]}` → `AUTH{prova[32]}` e,
   **já cifrado**, `JOIN{nick}` ou `RESUME` → `WELCOME{peer_id, lista de peers, session_token, room_name}` ou
   `REJECT{motivo}`. A senha **nunca** trafega, nem nada que sirva para testá-la depois: cada palpite custa uma
   conexão, e o Host bloqueia o IP que erra demais. Parcela que daria uma chave conhecida → recusa.
   O convidado prova primeiro (o Host conta os erros); o Host prova ao mandar um quadro que abre. Quem não prova é
   recusado antes de mandar documento. A única resposta em claro aceita depois do `AUTH` é o `REJECT`.
   Senha **obrigatória** ao ouvir fora de `127.0.0.1`.
   Quem o Host tirou recebe `REJECT(Removed)`, também ao tentar `RESUME` com a sessão antiga; de quem foi
   banido, qualquer `JOIN` da mesma origem (`PeerKey`) recebe `REJECT(Banned)` até a sala fechar.
   `app_version` é comparada com `kCoopAppVersion` (`coop_protocol.hpp`): divergência →
   `REJECT(VersionMismatch)` antes mesmo do `CHALLENGE`. `PING`/`PONG` **antes de `AwaitReady`/
   `Ready`** são recusados pelo Host (`ProtocolError`) e descartados pelo Cliente — um intruso não
   usa ping para segurar vaga nem para fazer o outro lado ecoar payload. O relógio do handshake
   conta desde a **conexão** (`MsSinceConnect()`), não desde o último quadro.
2. **Snapshot** — `SNAPSHOT_BEGIN{total_bytes u64, crc32, base_seq u64, origin_x i32, origin_y i32}` (`origin`, protocolo 16: quanto o desenho já andou na folha desde que a sala abriu, para as guias do convidado seguirem) + `SNAPSHOT_CHUNK`* +
   `SNAPSHOT_END`. O conteúdo é o `.draw` do Host serializado em memória (`DrawIO` em buffer, C0).
   `base_seq` = `CoopAuthority::LastSeq()` **no instante da cópia** (não no envio): a réplica
   nasce com `last_seq_ = base_seq`, então recusa qualquer commit com `seq <= base_seq`. Commits
   com `seq > base_seq` gerados durante a transferência ficam **enfileirados** para esse cliente
   e são entregues após `READY`.
3. **Sessão** — mensagens §5. `seq` (`u64`) é global, atribuído pelo Host, estritamente crescente.
4. **Saída** — `BYE` ou timeout → Host difunde `PEER_LEFT`; traço em andamento do peer é descartado.
   Reconexão = novo handshake + novo snapshot.

**Canal cifrado** (protocolo 15, `net/coop_secure_channel.hpp`). Depois do `AUTH`, cada quadro viaja dentro de
um `SEALED` (74): tipo e conteúdo cifrados e autenticados (XChaCha20-Poly1305, Monocypher), com uma chave por
sentido, nova a cada conexão e trocada a cada quadro. O selo é posto em `CoopConnection::WriteNow`, na ordem em que os bytes vão
para o socket: as duas pistas (§ urgente e fila) e os pedaços (`FRAGMENT`) continuam iguais por dentro. Quadro
alterado, repetido, fora de ordem ou em claro derruba a conexão; quem caiu volta pelo `RESUME`.

---

## 5. Mensagens

`C→H` cliente para Host · `H→*` Host para todos · `H→C` Host para um cliente.

| Tipo | Nome | Direção | Payload | Fase |
|---|---|---|---|---|
| 1–6 | `HELLO` `CHALLENGE` `AUTH` `WELCOME` `REJECT` `BYE` | handshake | §4 | C1 |
| 7–8 | `PING` `PONG` | ambos | `u64` eco | C1 |
| 10–13 | `SNAPSHOT_BEGIN/CHUNK/END`, `READY` | H→C / C→H | §4 | C1 |
| 20–22 | `PEER_JOINED` `PEER_LEFT` `PEER_ROLE` | H→* | `peer_id`, nick, cor, papel | C1 |
| 23 | `CURSOR` | C→H→* | `x,y f64` canvas, `tool u8`, `layer_id i32` | C1 |
| 24 | `ROOM_SETTINGS` | H→* | `mode u8` (§6b); enviado após `WELCOME` e a cada mudança | C2 |
| 53 | `LAYER_OWNERS` | H→C | tabela completa `n × (layer_id i32, owner u16)`; após o snapshot | C2 |
| 54 | `LAYER_OWNER` | H→* | `layer_id i32`, `owner u16` (criação, saída de convidado, transferência) | C2 |
| 55 | `LAYER_TREE` | H→* | `seq u64` + `n ×` camada (§6c): id, tipo, pasta-mãe, nome, opacidade, mesclagem, flags, cores, etiqueta — de baixo para cima; **estado completo**, não diferença | C3a |
| 56 | `LAYER_EDIT_REQUEST` | C→H | `client_ref` + `n ×` mudança (§6c): id (negativo = pasta nova provisória), campos marcados, `below_id`, valores | C3a |
| 30 | `STROKE_BEGIN` | C→H, H→* (prévia) | `client_ref u32`, `target_layer_id i32`, `BrushParams` **completo**, `Color32` | C2 |
| 31 | `STROKE_POINTS` | C→H, H→* | `client_ref`, `n ≤ kMaxPointsPerFrame` × `StrokePoint` (6 × f64) | C2 |
| 32 | `STROKE_END` | C→H, H→* | `client_ref` | C2 |
| 40 | `COMMIT` | H→* | `seq`, `author`, `client_ref`, `kind`, `layer_id`, `tile_count`, `wet_clock`, `mask_state`, `dx`, `dy`, `crc` do mover | C2 |
| 41 | `COMMIT_TILE` | H→* | `seq`, `tx,ty i32`, `version u32`, `enc u8`, dados | C2 |
| 42 | `REJECTED` | H→C | `client_ref`, motivo | C2 |
| 50–51 | `LAYER_OP_REQUEST` / `LAYER_OP` | C→H / H→* | `Add` (C2, com `layer_type` desde C3b); `MergeDown` e `Duplicate` (C3a: o Host responde com `LAYER_TREE` + `COMMIT` dos tiles) | C2/C3a/C3b |
| 52 | `LINEWORK_OP` | H→* | `seq u64`, `author u16`, `client_ref u32`, `layer_id i32`, **`n × LineworkStroke` com id definitivo** — estado completo do modelo vetorial, não diferença (§6d). Vai em pedaços de até 512 KiB (`último u8`, bytes), seguidos e na ordem (protocolo 16) | C3b |
| 57 | `LINEWORK_OP_REQUEST` | C→H | `client_ref`, `layer_id`, `kind` (Add/Remove/Replace), `stroke_id`, `more_follow u8` (protocolo 14: há mais operações do mesmo gesto; o Host só difunde na última), `LineworkStroke` (nós, cor, flags) | C3b |
| 60 | `DELTA_SUBMIT` | C→H | `client_ref`, `layer_id`, tiles com `base_version`, `enc u8`, `crc u32` e dados | C4 |
| 61 | `UNDO_REQUEST` | C→H | `seq` do próprio commit | C4 |
| 62–63 | `LAYER_CHECKSUM` / `RESYNC_REQUEST` | H→* / C→H | `layer_id`, `crc32` | C4 |
| 64 | `CUSTOM_TIP_DATA` | ambos | hash + imagem da ponta | C2 |
| 65 | `TILE_VERSIONS` | H→C | até 4096 `(layer_id, tx, ty, versão)` por quadro, depois do snapshot | C4 |
| 66 | `REDO_REQUEST` | C→H | `client_ref`, `target_seq` = seq do `COMMIT` de Undo a refazer | C4 |
| 75 | `MOVE_SUBMIT` | C→H | `client_ref`, `dx`, `dy`, lista de planos | C4 |
| 67 | `ACK` | ambos | `received u64`: quantos quadros **confiáveis** do outro lado já chegaram (§6f) | F35 |
| 68 | `RESUME` | C→H | no lugar do `JOIN`: `nick`, `session_token[16]`, `received u64` | F35 |
| 69 | `RESUMED` | H→C | `received u64`, `snapshot u8` (1 = documento inteiro a seguir), `document_replaced u8` (1 = o canvas mudou de tamanho enquanto ele estava fora: a fila dele não vale mais), lista de peers | F35 |
| 70 | `PEER_LINK` | H→* | `peer_id u16`, `online u8`: caiu e está reconectando, ou voltou | F35 |
| 72 | `DOCUMENT_RESET` | H→C | vazio: o canvas mudou de tamanho; o documento inteiro vem a seguir | F44d |
| 73 | `JOIN` | C→H | `nick`: entra como participante novo, depois da prova (§4) | 15 |
| 74 | `SEALED` | ambos | um quadro inteiro cifrado (§4, canal cifrado) | 15 |

**`BrushParams` completo**: todos os campos de `brush_params.hpp` (inclui `tip_angle_deg`,
`follow_direction`, `roundness`, textura, blotmap). O formato `DRAWSTRK` v1 de `stroke_session.cpp`
**não serve**: omite esses campos. Ponta customizada vai por **hash**; Host pede `CUSTOM_TIP_DATA`
se não conhece.

**Tile** (`COMMIT_TILE`): 256×256 `Color32` **straight** (ADR-001), `enc = 0` vazio (tile
removido) ou `1` zlib. Um commit só é aplicado quando **todos** os `tile_count` tiles chegaram,
como **uma** atualização atômica.

---

## 6. Regras de Aplicação

- **Traço (C2)**: o autor pinta a prévia localmente e transmite `BEGIN/POINTS/END` enquanto desenha;
  o Host repassa como prévia aos outros (overlay por peer, nunca no `Canvas`) e, no `END`, aplica
  com o `BrushEngine` daquele peer na **camada alvo explícita**, faz commit e difunde
  `COMMIT`+tiles. Todos substituem os tiles. `REJECTED` (camada removida/travada, espectador) →
  o autor faz rollback da prévia.
- **Prévia não muda ao soltar (2026-12-01)**: a réplica conhece os tiles do traço **em andamento**
  (`TrackLocalStroke`) e dos pendentes. Commit que chega para um tile que um traço meu ainda não
  confirmado já pintou **não sobrescreve** o tile local (oficial anterior + minha prévia): vira a
  nova **base** daquele traço (rebase). Na confirmação, tiles que a prévia pintou e o Host não
  voltam à base oficial (sem sobra permanente). Troca declarada: o traço de **outra pessoa** num
  tile sob a minha prévia aparece quando o meu commit chega (≈ 1 RTT), em vez de apagar a minha.
- **Catch-up do estabilizador**: todo tique do timer vai à sala (mesmo sem passo), como
  `UpdateStroke(último ponto cru)` — equivalente exato a `StepCatchUp`; omitir o tique sem passo
  desalinhava o relógio do estabilizador do Host (mesa parada mandando eventos).
- **Versão por tile**: `(layer_id, tile)` → `u32`, incrementada pelo Host a cada commit.
- **Camadas (C3)**: só o Host aloca `Layer::Id()` (I1). `CropCanvas` → novo snapshot para todos.
- **Ferramentas não-traço (C4)**: `DELTA_SUBMIT` com `base_version`; Host aceita só se todas as
  versões batem (compare-and-swap), senão `REJECTED(conflito)` + reenvio dos tiles atuais.
- **Simetria do traço (F41f, protocolo 9)**: `STROKE_BEGIN` leva, no fim, as cópias da simetria:
  o centro (`f64 x, y`), a quantidade (`u8`, no máximo 15) e, por cópia, os quatro coeficientes da
  transformação (`f64`, nenhum passa de 1), se é espelho (`u8`), o ângulo (`f64`) e, desde o protocolo
  17, o deslocamento (`f64 x, y`) do espelho cuja linha não passa pelo centro. Sem simetria a
  quantidade é 0. O Host tem um motor por cópia e entrega cada ponto ao original e depois a cada
  cópia, a mesma ordem de quem pintou (`brush/stroke_copy.hpp` nos dois lados). O gesto inteiro é
  um `COMMIT` só, com os retratos de antes do gesto: um desfazer na sala tira o original e as
  cópias. A prévia de quem assiste desenha a linha do original e a de cada cópia.
- **Envio em duas pistas (protocolo 9)**: cada conexão (`CoopConnection`) manda os quadros comuns
  em ordem, entregando ao socket só um pouco de cada vez (32 KiB); o resto espera na conexão.
  Cursor, ping e pong — e, do Host, a prévia do traço dos outros (`STROKE_BEGIN/POINTS/END`) — são
  escritos na hora e passam à frente do que espera (`IsUrgentFromHost` / `IsUrgentFromGuest`). O
  checksum de camada fica na pista comum: só vale depois dos commits enviados antes dele. Quadro
  comum maior que 16 KiB viaja em pedaços, mensagem **71 `FRAGMENT`** (`u8 last` + bytes do quadro
  original, cabeçalho incluído); um urgente pode passar entre dois pedaços e a outra ponta remonta
  antes de entregar (pedaço inválido derruba a conexão). A numeração do fluxo confiável conta
  quadros inteiros, não pedaços. O buffer de envio do sistema fica limitado a 64 KiB pedidos (o
  Linux reserva o dobro): o que está à frente de um quadro urgente cabe nesse buffer mais 32 KiB.
- **Desfazer de gesto em várias camadas**: os commits de um gesto chegam um a um; o convidado só
  oferece o desfazer (ou o refazer) quando todos os commits do último gesto foram confirmados.
- **Commit de traço só com a diferença (protocolo 9)**: `COMMIT_TILE` leva o CRC-32 do conteúdo
  (`u32`, depois da versão) e os pixels podem vir como `ZlibXor` (2): zlib da diferença (XOR) para o
  conteúdo que o ladrilho tinha antes do commit. O Host só usa isso em **traço, delta, desfazer e
  refazer** e só no ladrilho em que todos os participantes têm o conteúdo de antes: nenhum commit
  nesse ladrilho desde que o traço começou, nenhum outro traço aberto por cima dele, nenhum
  documento ou ladrilho avulso enviado a alguém desde então e, no traço, menos da metade do ladrilho
  mudou; nos outros, vai a menor das duas formas. Fora disso, e em mesclar e reenvio, o ladrilho vai inteiro (`Zlib`).
  Quem recebe aplica a diferença sobre o conteúdo oficial que tem (o próprio ladrilho, ou a base
  do traço dele ainda não confirmado que cobre o ladrilho) e confere o CRC. Se não bate, o ladrilho
  e a versão dele ficam como estavam e ele pede de novo **só os ladrilhos que não fecharam**
  (`RESYNC_REQUEST` com a lista; lista vazia = a camada inteira). A umidade nunca vai como
  diferença.
- **Delta como diferença (protocolo 18)**: o `DELTA_SUBMIT` também pode levar `ZlibXor`, com o CRC do conteúdo
  novo. O convidado só usa quando a base é com certeza a oficial na `base_version`: nada dele sem confirmação
  no ladrilho, nenhum pedido de desfazer ou refazer sem resposta, e o retrato de antes com o CRC do último
  commit. O Host aplica sobre o próprio ladrilho ou, com traço aberto por cima, sobre o retrato de antes desse
  traço, e confere o CRC. Se nenhuma base fecha, `REJECTED(conflito)` + o ladrilho atual, sem mexer no desenho.
- **Mover por comando (protocolo 18)**: `MOVE_SUBMIT` leva o deslocamento e a lista de planos (camadas e máscaras,
  sem repetir; até 4096). O plano `i` responde pelo pedido `client_ref + i`, com permissão conferida um a um. O Host
  desloca o plano oficial, descarta o que saiu da folha e manda um `COMMIT` com `dx i32`, `dy i32`, `crc u32` e
  `tile_count = 0`. Quem recebe faz a mesma conta sobre o conteúdo oficial (sem as próprias prévias) e soma 1 à
  versão de cada ladrilho que tinha ou passou a ter desenho. O CRC cobre esses ladrilhos em ordem de (tx, ty): posição
  e CRC de cada um. Não fechou → nada muda e `RESYNC_REQUEST` do plano. Com traço aberto no plano o Host manda os
  ladrilhos no lugar (`dx = dy = 0`). Um ladrilho na fila antes de um mover não pode ser trocado por um de depois.
- **Confirmação ao autor (protocolo 10)**: o convidado que fez um traço ou um delta já tem os
  pixels. No lugar deles recebe `Same` (3): o endereço, a versão e o CRC, menos de 64 bytes por
  ladrilho. Ele confere contra o conteúdo que mandou, guardado até a confirmação (dividido com a
  camada, sem cópia), e não mexe no ladrilho: um traço novo ou a prévia de uma ferramenta por cima
  ficam. Se não fecha, pede o ladrilho. O Host não confirma, e manda os pixels, quando outro commit
  ou outro traço mexeu no ladrilho no meio, ou quando ainda há pixels dele na fila do autor.
- **Ladrilho ultrapassado na fila (protocolo 10)**: quando um commit novo traz um ladrilho inteiro,
  os quadros mais velhos desse ladrilho que ainda esperam na fila do participante perdem os pixels e
  viram `Superseded` (4), que quem recebe pula. O quadro continua no lugar para a contagem do fluxo
  confiável não mudar. Uma diferença também vira ladrilho inteiro quando isso pesa menos que tudo
  que espera por ela. Vale igual para quem caiu e vai voltar. Enquanto o commit novo não chega, o
  participante vê o ladrilho velho ao lado dos novos. A fila do convidado para o Host não é limpa:
  cada delta depende da versão do anterior.
- **Conferência periódica** (`LAYER_CHECKSUM`): o Host pula a camada com um traço em andamento, o
  convidado ignora a conferência de uma camada em que tem edição a caminho, e a limpeza da fila
  tira as conferências que esperavam. Sem isso a soma não bate e a camada inteira vem à toa.
- **Liquify (F22d)**: vai por `DELTA_SUBMIT`, sem mensagem própria. Cada gesto é aplicado ao soltar
  (um delta por camada, no mesmo gesto). A prévia fica no documento de quem deforma só durante o
  gesto; se a sala escreve nesses tiles no meio dele, o convidado refaz a prévia por cima do que
  chegou e o anfitrião aplica o gesto na hora. A máscara da camada deforma junto e vai no plano dela (§6g); a umidade não deforma.
- `DELTA_SUBMIT` acima de 1 MiB vai em partes (`more = 1`, mesmo `client_ref`), aplicadas de uma vez na última. `RESYNC_REQUEST` sem lista de ladrilhos devolve todas as posições de tile do canvas, inclusive vazias.
- **Desfazer (C4)**: só o próprio commit, só se nenhum tile dele mudou de versão depois.
  O `Ctrl+Z` vale para o gesto mais novo na hora da tecla. Se o Host ainda não o confirmou, o
  convidado segura o pedido até o `seq` chegar (`CoopHistoryRequests`); o `Ctrl+Y` faz o mesmo, e um
  anula o outro antes de sair. Pedido recusado por um gesto próprio mais novo devolve o passo à fila.
  O Host guarda como desfazer os últimos 64 commits **de cada participante** (antes de 2026-12-17
  eram 64 da sala inteira, e o traço de um tirava da fila o de outro). O total de ladrilhos
  guardados tem teto (1024, 256 MiB): passando dele sai o registro mais antigo de quem mais
  guarda, nunca o que acabou de entrar.
- **O que o desfazer da sala não cobre**: estrutura de camadas (criar, apagar, mover, mesclar,
  duplicar, propriedades) e edição de Linework. O `Ctrl+Z` passa por cima delas e desfaz a última
  mudança de pixels de quem pediu. A edição de Linework chega como commit de traço, mas não entra
  na fila de desfazer do convidado (o Host não guarda como desfazê-la).
- **Histórico local**: em sessão, `HistoryManager::Undo/Redo` fica **desativado** (I7); vale só o
  par `UNDO_REQUEST`/`REDO_REQUEST` acima. Ambos exigem que o `seq` alvo seja do próprio autor e
  que as versões dos tiles ainda batam (CAS). O UNDO guarda o tile retirado para o REDO poder
  devolvê-lo; um commit novo nos mesmos tiles descarta os REDOs pendentes.

### 6g. Máscara de camada (F25, protocolo 11; de pasta, protocolo 14; de Linework, protocolo 16)

A máscara é um segundo **plano** da camada (`net/coop_plane.hpp`). O campo `layer_id` de traço,
`COMMIT`/`COMMIT_TILE`, `DELTA_SUBMIT`, `TILE_VERSIONS`, `LAYER_CHECKSUM` e `RESYNC_REQUEST` endereça
um plano: o id da camada (pixels) ou `id | 1 << 30` (máscara). Versões, conflito, diferença,
confirmação ao autor, fila e conferência valem por plano, então pintar na camada e na máscara no
mesmo ladrilho não conflita. A permissão é a da camada. `LAYER_TREE` recusa id com esse bit.

| Regra | Decisão |
|---|---|
| Estado (sem máscara, ligada, desativada) | vai no `COMMIT` (`mask_state u8`: 0 não mudou, 1 nenhuma, 2 ligada, 3 desativada) e no `DELTA_SUBMIT` (`antes u8`, `depois u8`), nunca no `LAYER_TREE`: chega junto dos ladrilhos dela |
| Mudar o estado | só entra se a máscara está no Host como quem pediu a viu; senão `REJECTED(conflito)` |
| Excluir ou unir | recusado se a máscara tem no Host ladrilho que o pedido não cobre, ou um traço aberto nela: não apaga o que outro acabou de pintar |
| Unir à camada | delta dos pixels e delta da máscara no mesmo gesto: um desfazer só |
| Máscara tirada com um traço aberto nela | o Host descarta o traço para todos; não entra no desfazer |
| Mover, Ctrl+T, liquify | os dois planos no mesmo gesto |
| Duplicar, mesclar abaixo | o Host manda também o plano da máscara (na mescla, a de baixo fica sem ela) |
| Local, não trafega | se eu pinto na camada ou na máscara, o vermelho e "mostrar só a máscara" |

A prévia do traço dos outros na máscara é vermelha quando esconde e de borracha quando mostra.

### 6b. Permissões da sala (decisões do usuário, 2026-12-01)

| Regra | Decisão |
|---|---|
| Modo (`ROOM_SETTINGS.mode`, **uma** escolha) | `0` **Cada um nas suas camadas** · `1` **Livre** · `2` **Só o anfitrião pinta** |
| Anfitrião | edita **qualquer** camada em qualquer modo |
| Camadas existentes ao abrir a sala | dono = anfitrião (`0`) |
| Camada criada por alguém | dono = quem criou (o Host aloca o `Layer::Id()` e difunde `LAYER_OWNER`) |
| Convidado sai | as camadas dele passam ao anfitrião (`LAYER_OWNER` para cada uma) |
| Transferência | só o anfitrião passa uma camada a outro participante (escolhido pelo apelido) |
| Mudar o modo com a sala aberta | só o anfitrião, pelo menu Conexão; `ROOM_SETTINGS` para todos + aviso |
| Interface | faixa na cor do dono + apelido na linha da camada |

**Quem pode editar a camada `L`** (traço, apagar, propriedades, mover...): o anfitrião sempre; no modo
`Livre`, todos; no modo `Cada um nas suas camadas`, só `dono(L)`; no modo `Só o anfitrião`, só ele.
O **Host verifica** toda mutação recebida (`REJECTED(nao_permitido)`); o cliente também bloqueia na
origem, com aviso, para não mostrar uma prévia que seria recusada.

### 6c. Estrutura de camadas e pastas (C3a, decisões do usuário, 2026-12-01)

| Regra | Decisão |
|---|---|
| Pasta | tem **dono** = quem criou (mesma tabela de donos das camadas) |
| Pôr/tirar camada de uma pasta | quem pode editar a **camada** (pode ser a pasta de outra pessoa) |
| Renomear, propriedades, remover pasta | quem pode editar a **pasta**; remover pasta com filha que a pessoa não pode editar → recusado |
| Mover pasta | leva as filhas junto mesmo que sejam de outros (elas "andam" com a pasta) |
| Mesclar com a de baixo | só se pode editar **as duas** (anfitrião sempre); resultado fica com o dono da de baixo; só Raster |
| Duplicar | qualquer camada que a pessoa vê (não no modo "Só o anfitrião"); a cópia é de quem duplicou; Linework fica para a C3b |
| Recolher/expandir pasta | **local**: não trafega, cada um recolhe o seu |

**Como sincroniza (estado, não replay):** a hierarquia é lista plana + `ParentFolderId`, sem garantia
de filhas contíguas; repetir a lógica da UI em cada máquina diverge. Então:
- O **Host** difunde `LAYER_TREE` (estado completo) depois de **qualquer** mudança aceita; cada réplica
  se ajusta a ele (`Canvas::SetLayerOrder` só permuta, cria/remove/atualiza o que difere). Converge
  por construção.
- O **convidado** faz a operação na própria UI (prévia), calcula a **diferença** contra a última
  árvore oficial e manda `LAYER_EDIT_REQUEST`. Quem "andou" numa reordenação é escolhido pela
  subsequência crescente de maior peso, com peso alto para camadas que ele não pode editar (troca
  de vizinhas nunca vira "mover a camada do outro"). Pedido inválido é recusado inteiro (atômico);
  o convidado verifica antes de enviar e desfaz na hora, com aviso.
- Antes de aplicar uma `LAYER_TREE`, o convidado envia o que ainda não enviou (nada se perde).

### 6d. Linework na sala (C3b, 2026-12-01)

| Regra | Decisão |
|---|---|
| Verdade | o **modelo vetorial** do Host (nós de controle), não os pixels rasterizados |
| `LineworkStrokeId` | alocado **pelo Host** (`LineworkModel::NextId`), invariante I1; o convidado usa id provisório só na prévia |
| Intenção → estado | o convidado manda `LINEWORK_OP_REQUEST` por transação da UI (`LineworkChangeLog`); o Host aplica, re-rasteriza e difunde `LINEWORK_OP` com o **estado completo** |
| Quem edita | as mesmas regras de §6b (`CanEdit` por camada); recusa reenvia o estado oficial e desfaz a prévia |
| Pixels | chegam no `COMMIT` seguinte (seq maior), sempre do Host — a rasterização usa `double`/`float`/`lround` e pode divergir 1 canal entre Linux e Windows |
| Camada Linework nova | `LAYER_OP_REQUEST.layer_type` (C3b); `LAYER_TREE` já carrega o `type` |
| Duplicar camada Linework | `LAYER_TREE` cria a camada, `LINEWORK_OP` leva o modelo clonado, `COMMIT` leva os tiles |
| Limites | o Host não confia no tamanho do traço: pinta só dentro da folha, lê o pedido sem calcular a curva e recusa (`Invalid`) o que faria o estado da camada passar de 4 MiB. A camada do próprio anfitrião vai até 32 MiB; acima disso, só os ladrilhos. Teste `CoopLineworkLimits` |
| Mesclar | continua **recusado** para Linework (não há mescla vetorial → raster sem perda) |

**Por que estado e não replay:** dois participantes podem gerar o mesmo id provisório ao mesmo tempo; só
o Host sabe o próximo id livre. Difundir o estado (como `LAYER_TREE` em §6c) resolve colisão, rejeição
e convergência de uma vez. Custo medido: **438 B para 2 traços**; um `COMMIT` por transação cobre todos
os tiles ativos **mais a área suja** (para limpar tiles que esvaziaram).

### 6f. Queda e retomada de conexão (F35, 2026-12-09)

Enquanto a conexão vive o TCP entrega tudo em ordem; o que se perde é o que estava em trânsito na
queda. Para retomar sem aplicar nada duas vezes nem fora de ordem, cada sentido tem um **fluxo
confiável**:

- **Quadros confiáveis** (`coop_reliable.hpp`). C→H: traço (`BEGIN/POINTS/END`), `CUSTOM_TIP_DATA`,
  pedidos de camada, Linework, delta, mover, desfazer e refazer. H→C: `COMMIT`, `COMMIT_TILE`, `REJECTED`,
  `LAYER_OP`, `LINEWORK_OP`, `LAYER_TREE`, `LAYER_OWNER(S)`, `ROOM_SETTINGS`, `TILE_VERSIONS`. O resto
  é efêmero (cursor, ping, prévia do traço dos outros, presença, checksum) e nunca é reenviado.
- **Contagem**: cada lado numera na ordem de envio os quadros confiáveis que manda (o número não
  vai no fio) e guarda os que o outro ainda não confirmou. O fluxo do Host para um convidado começa
  logo depois do `SNAPSHOT_END`.
- **`ACK{received}`**: quem recebe junta uma rajada (`kAckDelayMs` = 50 ms) e confirma de uma vez. Número
  menor que o já confirmado ou maior que o enviado → `ProtocolError`.
- **`WELCOME`** leva um `session_token[16]` aleatório. Ele só identifica a participação: quem volta
  ainda prova a senha. Só viaja cifrado.
- **Queda**: o participante autenticado que cai sem `BYE` e sem ser recusado fica **suspenso** no
  Host por `kResumeWindowMs` (60 s): mesmo `peer_id`, mesmas camadas, desfazer e traço pela metade
  intactos; as edições dos outros entram na fila dele. Os demais recebem `PEER_LINK{online = 0}`,
  não `PEER_LEFT`. Vencido o prazo vale a regra de saída (§6b).
- **Redimensionar o canvas** (F44d): só o anfitrião. Ele fecha os traços abertos, muda o documento, zera versões e
  desfazer da sala e manda `DOCUMENT_RESET` + documento inteiro a todos. Os fluxos confiáveis recomeçam do zero
  nos dois sentidos; o que estava a caminho falava do documento antigo e é descartado.
- **Volta**: `HELLO` → `CHALLENGE` → `AUTH` → `RESUME` → `RESUMED`.
  - Cada lado reenvia só os quadros depois do `received` que o outro informou. Um traço cortado no
    meio continua do ponto seguinte, com os mesmos pontos e tempos (I8).
  - `RESUMED{snapshot = 1}`: o Host não guarda mais o que o convidado perdeu (fila estourada, ou
    ele caiu ainda recebendo o documento). Segue o snapshot normal, o fluxo do Host recomeça do
    zero e a fila do convidado é reenviada depois do `READY`.
  - Token desconhecido ou vencido: o Host trata o `RESUME` como `JOIN` (participante novo, outro
    `peer_id`); o convidado descarta a fila.
  - Se a conexão antiga ainda parece viva no Host, a nova (token + senha) a substitui.
- **Repetição**: os pedidos de um convidado saem com `client_ref` crescente; um pedido cujo
  `client_ref` não passa do maior já visto é ignorado.
- **Tetos** (`ResendLimits`): 65 536 quadros ou 64 MiB por fila. Passando disso a fila é largada: a
  conexão viva segue, mas quem cair precisa do documento inteiro. No convidado **sem conexão**,
  estourar encerra a sessão com aviso.
- **Convidado fora do ar**: o documento continua editável; as ações vão para a fila. Tenta
  reconectar com espera que dobra (`kReconnectBaseMs` a `kReconnectMaxMs`) até o prazo.

### 6e. Descoberta de rede (P2 item 10, 2026-12-01)

`NetworkKind` ordena os endereços oferecidos ao anfitrião: Tailscale → ZeroTier → Radmin →
Hamachi → LAN → Outros → **`VirtualAdapter`** (Docker, `veth*`, `br-*`, `virbr*`, WSL/`vEthernet`,
VMs) sempre no fim. O **nome da interface tem prioridade sobre o bloco IP**: uma `docker0` com
endereço `100.64/10` (bloco Tailscale) continua sendo rede virtual, não VPN. IPv6 global e ULA
entram na lista depois do IPv4 do mesmo ranking e são formatados como `[ipv6]:porta`
(`FormatHostPort`); `CoopJoinDialog` aceita hostnames/MagicDNS (`nome.ts.net`).

A posse é **estado da sessão**, não do documento: **não** vai para o `.draw` (inviolável 7 — o
formato de arquivo não muda por causa do Coop) e some ao encerrar a sala.

---

## 7. Segurança e Privacidade

- Tudo depois da prova da senha vai cifrado, com sigilo futuro (descobrir a senha amanhã não abre a conversa de
  hoje). Quem escuta ainda vê os IPs, o horário e o volume de dados.
- Não protege de quem **tem** a senha: um participante com ela pode se passar pelo anfitrião. Senha vazia só em
  `127.0.0.1`.
- Limites §3 contra exaustão de memória; o convidado também limita o que aceita do Host.
- Todo `.draw`/tile/Linework recebido passa pelos **mesmos validadores** do carregamento de arquivo.

---

## 8. Ações Proibidas

- Aplicar mutação remota que **não** veio de `COMMIT`/`LAYER_OP` sequenciado pelo Host.
- `memcpy` de struct no fio; depender de ordem de avaliação de argumentos ao (de)serializar.
- `<Q*>` em `core/`, `brush/`, `render/`, `io/` (G3): Qt de rede só em `src/net/` e `ui/`.
- Aumentar `kMaxFramePayload` em vez de fatiar.
- Replicar estado de usuário (seleção, camada ativa, view) como se fosse documento.

---

## 9. Gate de Verificação
- `test_coop_resume` e `test_coop_resume_ui` (F35, §6f): socket cortado no meio de um traço, de
  uma operação de camada, do snapshot e com fila; mensagem repetida; fila do Host estourada; prazo
  vencido; teto da fila do convidado; `ACK`/`RESUME` fora da faixa, token e senha errados.
- `test_net_protocol`: ida e volta de cada mensagem; quadro truncado, `magic`/versão errados,
  `payload_len` acima do limite, string longa, contagem de pontos/tiles mentirosa → recusa sem crash.
- `test_coop_session` (loopback, 1 Host + 2 clientes no mesmo processo): hash do canvas idêntico
  após entrar, após traços simultâneos no **mesmo tile** e após cada `HistoryType`.
- Permissões (§6b): em cada modo, traço em camada alheia é recusado/aceito conforme a tabela; o
  convidado que sai tem as camadas transferidas ao anfitrião; transferência e troca de modo chegam
  a todos; nenhum canvas diverge depois de uma recusa.
