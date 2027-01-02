# test_suite_net: Draw Coop (draw_net). Um bloco por conjunto.

# --- CoopModel: sem rede ---
# F14 — previa do convidado nao muda ao soltar com commits atrasados (rebase na replica).
draw_suite_member(test_suite_net CoopModel CoopReplicaRebase test_coop_replica_rebase.cpp)
# F14/C3a — estrutura de camadas e pastas sem rede: arvore, diferenca, regras de dono (ficha 16 §6c).
draw_suite_member(test_suite_net CoopModel CoopLayerTree test_coop_layer_tree.cpp)
# F14/C3b — codec de Linework no fio, delta do modelo e id alocado pelo Host.
draw_suite_member(test_suite_net CoopModel CoopLinework test_coop_linework.cpp)
# F14/C1 — Draw Coop: protocolo de fio (codificacao pura, sem rede).
draw_suite_member(test_suite_net CoopModel NetProtocol test_net_protocol.cpp)
# F14/C2 — Draw Coop: mensagens de edicao (tracos, commits, camadas, permissoes).
draw_suite_member(test_suite_net CoopModel NetEditProtocol test_net_edit_protocol.cpp)
# F14/C2 — documento do Draw Coop sem rede (Host autoritativo + replicas, todos os modos de sala).
draw_suite_member(test_suite_net CoopModel CoopDocument test_coop_document.cpp)
# F21a — catálogo de parâmetros do pincel (integridade; JSON, coop e estado guardam o que ele diz).
draw_suite_member(test_suite_net CoopModel BrushParamCatalog test_brush_param_catalog.cpp)
# A conexão do coop sobre um transporte que não é TCP, com os bytes cortados em qualquer lugar.
draw_suite_member(test_suite_net CoopModel CoopTransport test_coop_transport.cpp)
# Contorno de grupo: cor/configurações no estado da árvore e no pedido de edição.
draw_suite_member(test_suite_net CoopModel CoopBorder test_coop_border.cpp)
# Desfazer da sala: cota por participante, teto de ladrilhos e Linework fora da fila do convidado.
draw_suite_member(test_suite_net CoopModel CoopUndoQuota test_coop_undo_quota.cpp)

# --- CoopLoopback: TCP em 127.0.0.1 ---
# F14 — broadcast: codifica o quadro uma vez em vez de uma vez por peer.
draw_suite_member(test_suite_net CoopLoopback CoopBroadcast test_coop_broadcast.cpp)
# F14/C4 — refazer cooperativo (espelha o UNDO_REQUEST).
draw_suite_member(test_suite_net CoopLoopback CoopRedo test_coop_redo.cpp)
# F14: Ctrl+Z e Ctrl+Y antes da confirmação, em fio com atraso: tiram o gesto da hora da tecla.
draw_suite_member(test_suite_net CoopLoopback CoopUndoPending test_coop_undo_pending.cpp)
# F39d — mover/Ctrl+T em várias camadas na sala: um desfazer para o gesto inteiro.
draw_suite_member(test_suite_net CoopLoopback CoopGroupGesture test_coop_group_gesture.cpp)
# Protocolo 18 — mover camada, máscara e pasta por comando: sem pixels, com desfazer, borda, CRC e permissão.
draw_suite_member(test_suite_net CoopLoopback CoopMoveCommand test_coop_move_command.cpp)
# F22d — liquify na sala: deltas do mesmo gesto, desfazer inteiro, escrita da sala no meio do gesto.
draw_suite_member(test_suite_net CoopLoopback CoopLiquify test_coop_liquify.cpp)
# F41f — simetria na sala: o traço leva as cópias, o Host refaz todas; um desfazer para o gesto.
draw_suite_member(test_suite_net CoopLoopback CoopSymmetry test_coop_symmetry.cpp)
# F25 — a máscara da camada na sala: criar, pintar, unir, excluir, desfazer, conflito e conferência.
draw_suite_member(test_suite_net CoopLoopback CoopMask test_coop_mask.cpp)
# Protocolo 9 — commit de traço só com a diferença de cada ladrilho; conferência por CRC.
draw_suite_member(test_suite_net CoopLoopback CoopCommitDiff test_coop_commit_diff.cpp)
# F66 — salas online: WebSocket, servidor de salas de mentira, convite e lista.
draw_suite_member(test_suite_net CoopLoopback CoopOnlineRoom test_coop_online_room.cpp)
# Protocolo 9 — duas pistas de envio: urgente passa à frente, quadro grande viaja em pedaços.
draw_suite_member(test_suite_net CoopLoopback CoopConnectionLanes test_coop_connection_lanes.cpp)
# A última mensagem chega mesmo a quem ainda mandava dados quando a conexão fechou.
draw_suite_member(test_suite_net CoopLoopback CoopLastWord test_coop_last_word.cpp)
# Protocolo 10 — confirmação ao autor, ladrilho ultrapassado fora da fila, desfazer por diferença.
draw_suite_member(test_suite_net CoopLoopback CoopQueue test_coop_queue.cpp)
# O convidado diante de um anfitrião falso: rajada em fatias, conferências com teto, documento enorme.
draw_suite_member(test_suite_net CoopLoopback CoopGuestGuard test_coop_guest_guard.cpp)
# Protocolo 15 — os dois lados provam a senha (CPace) e tudo vai cifrado: valores oficiais, escuta, impostor.
draw_suite_member(test_suite_net CoopLoopback CoopRemovePeer test_coop_remove_peer.cpp)
draw_suite_member(test_suite_net CoopLoopback CoopSecure test_coop_secure.cpp)
# F52 — mesclar visíveis e achatar na sala: o Host faz, todos terminam iguais; sem permissão, recusa.
draw_suite_member(test_suite_net CoopLoopback CoopMergeSession test_coop_merge_session.cpp)
# F44d — o anfitrião muda o tamanho do canvas com a sala aberta.
draw_suite_member(test_suite_net CoopLoopback CoopResize test_coop_resize.cpp)
# F14/C3b — Linework pela rede: Host + 2 convidados, ids alocados pelo Host, modelo + pixels.
draw_suite_member(test_suite_net CoopLoopback CoopLineworkSession test_coop_linework_session.cpp)
# Linework feito para derrubar a sala: coordenadas no limite, nós demais, traço grosso, camada enorme.
draw_suite_member(test_suite_net CoopLoopback CoopLineworkLimits test_coop_linework_limits.cpp)
# F14/C3a — estrutura de camadas pela rede (loopback): Host + 2 convidados, pastas/mesclar/duplicar.
draw_suite_member(test_suite_net CoopLoopback CoopLayerSession test_coop_layer_session.cpp)
# F14/C1 — Draw Coop: sessao real em loopback (Host + clientes, TCP em 127.0.0.1).
draw_suite_member(test_suite_net CoopLoopback CoopSession test_coop_session.cpp)
# F14/C2 — edicao do Draw Coop pela rede (loopback): convergencia, permissoes, entrada tardia.
draw_suite_member(test_suite_net CoopLoopback CoopEditSession test_coop_edit_session.cpp)

# --- Entrada própria no CTest (medem tempo ou derrubam conexões) ---
# F14 — backlog P1: TCP_NODELAY, FrameDecoder sem lixo, Ping estrito, lote de StrokePoints.
draw_suite_test(test_suite_net CoopP1Latency test_coop_p1_latency.cpp)
# F14/P2 — lacunas de robustez: versao obrigatoria, Pong pre-auth, base_seq, redes virtuais.
draw_suite_test(test_suite_net CoopP2Gaps test_coop_p2_gaps.cpp)
# F14 — endurecimento da conexao do Draw Coop (backlog P0): presenca, flush, half-open, snapshot grande.
draw_suite_test(test_suite_net CoopHardening test_coop_hardening.cpp)
# F35 — retomar depois de queda de conexao: corte no meio de traco, de operacao de camada, do
# snapshot e com fila; duplicata, historico estourado, prazo vencido e teto da fila.
draw_suite_test(test_suite_net CoopResume test_coop_resume.cpp)
# Traço pesado de convidado: pintado em fatias no anfitrião, com o laço rodando entre elas; queda no
# meio das fatias, prazo vencido e outra pessoa pintando junto não mudam o resultado.
draw_suite_test(test_suite_net CoopHeavyGuest test_coop_heavy_guest.cpp)
