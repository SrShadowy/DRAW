# test_suite_ui: interface (draw_ui). Um bloco por conjunto; no fim, os testes que montam a janela
# inteira, medem tempo ou precisam começar com o processo limpo (entrada própria no CTest).

# --- ToolsUi ---
draw_suite_member(test_suite_ui ToolsUi LineworkUi test_linework_ui.cpp)
# Caneta e borracha de seleção no canvas real e no painel de ferramentas.
draw_suite_member(test_suite_ui ToolsUi SelectionBrushUi test_selection_brush_ui.cpp)
draw_suite_member(test_suite_ui ToolsUi ToolsSuite test_tools_suite.cpp)
# F55: degradê com várias paradas, presets no settings.bin e no pacote de pincéis.
draw_suite_member(test_suite_ui ToolsUi Gradient test_gradient.cpp)
# F15 — rolar o painel com o cursor sobre um slider nao pode mexer no pincel (Caneta G "sem riscar").
draw_suite_member(test_suite_ui ToolsUi ToolPanelWheel test_tool_panel_wheel.cpp)
# Atalhos B/P/E e botões da faixa voltam ao último item usado na categoria (pincel/preset).
draw_suite_member(test_suite_ui ToolsUi ToolSelectionMemory test_tool_selection_memory.cpp)
draw_suite_member(test_suite_ui ToolsUi BucketOptions test_bucket_options.cpp)
draw_suite_member(test_suite_ui ToolsUi BucketGestures test_bucket_gestures.cpp)
draw_suite_member(test_suite_ui ToolsUi BucketShape test_bucket_shape.cpp)
# Quadro do Ctrl+T com o canvas visto de longe: linha, alças e clique com tamanho fixo na tela.
draw_suite_member(test_suite_ui ToolsUi TransformFrameZoom test_transform_frame_zoom.cpp)
# F51c: alça cruzando a borda oposta no Ctrl+T espelha (prévia e pixels confirmados).
draw_suite_member(test_suite_ui ToolsUi TransformMirror test_transform_mirror.cpp)
# F58: escalar e girar no Ctrl+T não mudam a cor da borda; só mover não muda byte nenhum.
draw_suite_member(test_suite_ui ToolsUi TransformEdge test_transform_edge.cpp)
# F45: toque e cópia da caneta (Windows Ink) não pintam.
draw_suite_member(test_suite_ui ToolsUi InputFilter test_input_filter.cpp)
# F51b: clique direito no canvas abre o menu da folha (espelhar/girar com desfazer).
draw_suite_member(test_suite_ui ToolsUi CanvasContextMenu test_canvas_context_menu_ui.cpp)

# --- LayersUi ---
# F38/F39 — grupos no canvas real: olho do grupo de cima, mover e Ctrl+T no conteúdo do grupo.
draw_suite_member(test_suite_ui LayersUi GroupGesturesUi test_group_gestures_ui.cpp)
draw_suite_member(test_suite_ui LayersUi IsolatedFolderUi test_isolated_folder_ui.cpp)
draw_suite_member(test_suite_ui LayersUi LayerClipboard test_layer_clipboard.cpp)
draw_suite_member(test_suite_ui LayersUi LayerThumbnail test_layer_thumbnail.cpp)
draw_suite_member(test_suite_ui LayersUi LayerSelection test_layer_selection.cpp)
draw_suite_member(test_suite_ui LayersUi LayerListScroll test_layer_list_scroll.cpp)
draw_suite_member(test_suite_ui LayersUi LayerDrop test_layer_drop.cpp)

# --- HeadlessUi ---
draw_suite_member(test_suite_ui HeadlessUi LayerColor test_layer_color.cpp)
draw_suite_member(test_suite_ui HeadlessUi BucketReference test_bucket_reference.cpp)
# F21h: tinta molhada entre traços (plano de umidade, pega, desfazer, mover). Fica no grupo de
# interface porque o mover (tools/move_tool) está no draw_ui.
draw_suite_member(test_suite_ui HeadlessUi WetPaint test_wet_paint.cpp)
# F37 — aviso de atualização: comparação de versões e leitura da release (sem rede).
draw_suite_member(test_suite_ui HeadlessUi UpdateCheck test_update_check.cpp)
draw_suite_member(test_suite_ui HeadlessUi GpuView test_gpu_view.cpp)
# docs/GPU.md, P1: quem desenha cada frente (vista e carimbo) e por quê.
draw_suite_test(test_suite_ui GpuStatus test_gpu_status.cpp)
# Preferências → Placa de vídeo: lista das placas da máquina, seletor e a página.
draw_suite_test(test_suite_ui GpuDevices test_gpu_devices.cpp)
# F64d: carimbo do dedo com mistura pela placa de vídeo, por tolerância contra o processador.
draw_suite_test(test_suite_ui GpuDab test_gpu_dab.cpp)
# docs/GPU.md §3.1: a tela durante o traço com a camada riscada na placa, contra o processador.
draw_suite_test(test_suite_ui GpuResidentUi test_gpu_resident_ui.cpp)
# F64: soltar um traço gigante devolve os pixels da placa em passos, com a janela livre.
draw_suite_test(test_suite_ui GpuStrokeLanding test_stroke_landing.cpp)
# F64b: o canvas como superfície da placa (pede os contextos divididos antes do QApplication).
draw_suite_test(test_suite_ui GpuSurface test_gpu_surface.cpp)

# --- DialogsUi ---
draw_suite_member(test_suite_ui DialogsUi AboutDialog test_about_dialog.cpp)
draw_suite_member(test_suite_ui DialogsUi BusyOverlay test_busy_overlay.cpp)
draw_suite_member(test_suite_ui DialogsUi Theme test_theme.cpp)
draw_suite_member(test_suite_ui DialogsUi IOFormats test_io_formats.cpp)
draw_suite_member(test_suite_ui DialogsUi CompositorLayers test_compositor_layers.cpp)
# F29 — janela de referencia (fora do documento).
draw_suite_member(test_suite_ui DialogsUi ReferenceImage test_reference_image.cpp)
# F69 — quadros em abas (e o board.json antigo), desfazer, puxadores, arrumar e a janela presa no canto.
draw_suite_member(test_suite_ui DialogsUi ReferenceBoardsUi test_reference_boards_ui.cpp)
# F69 — espelhar, P&B, recortar, notas e riscos no quadro; as soltas em volta do desenho, ligadas, fixadas e com caneta.
draw_suite_member(test_suite_ui DialogsUi ReferenceDeskUi test_reference_desk_ui.cpp)
draw_suite_member(test_suite_ui DialogsUi ReferenceEyedropperUi test_reference_eyedropper_ui.cpp)
draw_suite_member(test_suite_ui DialogsUi EyedropperLoupeUi test_eyedropper_loupe_ui.cpp)
# F42a/F42b — exportar sem o papel e camada por camada (arquivos, nomes, memória e diálogo).
draw_suite_member(test_suite_ui DialogsUi ExportUi test_export_ui.cpp)

# --- SettingsUi ---
draw_suite_member(test_suite_ui SettingsUi StatePersistence test_state_persistence.cpp)
# F9a — preferencias do usuario (settings.bin): round-trip, sanitizacao, corrupcao, migracao.
draw_suite_member(test_suite_ui SettingsUi UserSettings test_user_settings.cpp)
# F9b/F9c — perfis de layout (workspaces.bin): Default imutavel, fallback, saveState restaurado.
# Nivel puro: io/workspaces + Store Qt, sem montar a janela.
draw_suite_member(test_suite_ui SettingsUi WorkspaceProfiles test_workspace_profiles.cpp)
# F50 — "Abrir recente": lista no settings.bin e submenu do menu Arquivo.
draw_suite_member(test_suite_ui SettingsUi RecentFilesUi test_recent_files_ui.cpp)
# Processo próprio: chama a si mesmo e precisa do nome do executável.
draw_suite_test(test_suite_ui SessionMarker test_session_marker.cpp)

# --- BrushUi ---
draw_suite_member(test_suite_ui BrushUi BrushPipeline test_brush_pipeline.cpp)
# F47 — digitar o valor nos sliders do pincel (tamanho em px e as linhas em %).
draw_suite_member(test_suite_ui BrushUi BrushValueTyping test_brush_value_typing.cpp)
# F40 — pincéis organizados por sub-ferramenta (tópico) e tags: JSON, busca/filtro e editor.
draw_suite_member(test_suite_ui BrushUi BrushOrganization test_brush_organization.cpp)
# F34c — favoritos na barra da esquerda: settings.bin, drop/clique/reordenar/remover e menu "mais".
draw_suite_member(test_suite_ui BrushUi BrushFavorites test_brush_favorites.cpp)

# --- ColorUi ---
# F28 — vista em preto e branco: so na apresentacao (I7), sem tocar no documento.
draw_suite_member(test_suite_ui ColorUi ViewGrayscale test_view_grayscale.cpp)
draw_suite_member(test_suite_ui HeadlessUi RightAngleView test_right_angle_view.cpp)
# F30 — cores recentes e paleta extraida de imagem (settings.bin + amostras).
draw_suite_member(test_suite_ui ColorUi ColorPalette test_color_palette.cpp)
# F40d — paletas nomeadas e biblioteca de texturas na janela.
draw_suite_member(test_suite_ui ColorUi AssetsLibraryUi test_assets_library_ui.cpp)
# F40e — biblioteca de referências: miniatura, busca/tags, arrasto e caminho sumido.
draw_suite_member(test_suite_ui DialogsUi ReferenceLibraryUi test_reference_library_ui.cpp)
# F40f — pacote .drawassets: texturas na pasta, pincel remapeado e repetido pulado.
draw_suite_member(test_suite_ui BrushUi AssetsPackUi test_assets_pack_ui.cpp)
# F43 — formatos do seletor de cor (triângulo, esfera cromática, quadrado) e sliders debaixo da roda.
draw_suite_member(test_suite_ui ColorUi ColorWheelShapes test_color_wheel_shapes.cpp)

# --- CoopPanelsUi ---
# F14/C1 — Draw Coop na interface: menu Conexao, aba da sala e cursores remotos.
draw_suite_member(test_suite_ui CoopPanelsUi CoopServers test_coop_servers.cpp)
draw_suite_member(test_suite_ui CoopPanelsUi CoopUi test_coop_ui.cpp)
# F14/C2 — ganchos de edicao do Draw Coop na interface (CanvasWidget e painel de Camadas).
draw_suite_member(test_suite_ui CoopPanelsUi CoopEditUi test_coop_edit_ui.cpp)

# Tradução: todo texto do .ts traduzido e igual ao .qm embutido, telas do Designer cobertas.
draw_suite_member(test_suite_ui DialogsUi UiTranslation test_ui_translation.cpp)
set_property(SOURCE test_ui_translation.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_PROGRAM_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
)

# --- Entrada própria no CTest ---
draw_suite_test(test_suite_ui TileComposite test_tile_composite.cpp)
draw_suite_test(test_suite_ui PerfMonitor test_perf_monitor.cpp)
# F11 — Canvas flutuante: atalhos e drop sobrevivem ao reparent; geometria persiste.
draw_suite_test(test_suite_ui FloatingCanvas test_floating_canvas.cpp)
draw_suite_test(test_suite_ui UiInteractions test_ui_interactions.cpp)
# Repintura da tela durante o traço: só a vizinhança do carimbo, igual à repintura completa.
# Vista girada: emendas entre ladrilhos sem pixel da cor do papel.
draw_suite_test(test_suite_ui StrokeRepaint test_stroke_repaint.cpp)
draw_suite_test(test_suite_ui GroupOutlineRepaint test_group_outline_repaint.cpp)
# Traço pesado (pincel gigante, ou eventos da caneta acumulados): a tela repinta durante o traço,
# com o documento, o desfazer e os ganchos da sala iguais. Mede tempo: processo próprio.
draw_suite_test(test_suite_ui HeavyStrokePresent test_heavy_stroke_present.cpp)
# A mesma fila dentro de uma sala: o laço (e a rede) roda no meio do traço, outra pessoa pinta junto, e
# todos terminam com o mesmo desenho; troca do documento e fim da sala com fila pendente.
draw_suite_test(test_suite_ui CoopStrokeQueueUi test_coop_stroke_queue_ui.cpp)
# Fila do traço pesado: eventos vindos do sistema ficam guardados e são pintados em fatias, com a
# janela atendendo o laço de eventos; qualquer outra entrada esvazia a fila antes.
draw_suite_test(test_suite_ui StrokeQueueUi test_stroke_queue_ui.cpp)
# Pincelada em segundo plano (prova de conceito, DRAW_STROKE_WORKER=1): o traço de pigmento é
# pintado por um trabalhador numa geração privada e publicado ao fim do traço; bytes iguais aos de sempre.
draw_suite_test(test_suite_ui StrokeWorkerUi test_stroke_worker_ui.cpp)
# A mesma pincelada na janela inteira: o que espera por ela (desfazer, botão de camada) e o que não
# espera (ferramenta, vista, abrir menu, escolher camada).
draw_suite_test(test_suite_ui StrokeWorkerWindowUi test_stroke_worker_window.cpp)
draw_suite_test(test_suite_ui CanvasReorientUi test_canvas_reorient_ui.cpp)
# Anel do cursor durante o traço: com pincel grande e pressão leve, repinta só as faixas do anel.
draw_suite_test(test_suite_ui CursorRingRegion test_cursor_ring_region.cpp)
draw_suite_test(test_suite_ui AutosaveAsync test_autosave_async.cpp)
# O sistema encerra a sessão com desenho aberto; e falta memória no meio do traço (limita a própria).
draw_suite_test(test_suite_ui SessionEnd test_session_end.cpp)
draw_suite_test(test_suite_ui LowMemoryStroke test_low_memory_stroke.cpp)
# Copiar e encerrar: confere o código de saída do processo.
draw_suite_test(test_suite_ui ClipboardExit test_clipboard_exit.cpp)
draw_suite_test(test_suite_ui ImmersiveMode test_immersive_mode.cpp)
# F9b/F9c nivel UI: StartMain real (saveState byte a byte, TAB, dialogo de Preferencias).
draw_suite_test(test_suite_ui WorkspaceProfilesUi test_workspace_profiles_ui.cpp)
# F12 nivel UI: StartMain real (teclado + menus seguem o registry) e a pagina Preferencias -> Atalhos.
draw_suite_test(test_suite_ui ShortcutsUi test_shortcuts_ui.cpp)
# Barra de menus: ordem, menus sem item solto e letras de acesso sem repetição, em português e inglês;
# ícones e cantos redondos nos temas DRAW, nada disso no Soft Graphite.
draw_suite_test(test_suite_ui MenusUi test_menus_ui.cpp)
# F16 — editor de tema (Preferencias -> Interface): pagina gerada do esquema, preview ao vivo.
draw_suite_test(test_suite_ui ThemeEditor test_theme_editor.cpp)
# F14/C2 — ponta a ponta pela interface (duas janelas, menu Conexao, pintura com mouse).
draw_suite_test(test_suite_ui CoopE2EUi test_coop_e2e_ui.cpp)
# F66 — janela das salas (lista, convite ou IP, criar) e uma sala online pela interface.
draw_suite_test(test_suite_ui CoopRoomsUi test_coop_rooms_ui.cpp)
# F35 — queda e retomada pela interface (pintar fora do ar; recarga do documento na mesma aba).
draw_suite_test(test_suite_ui CoopResumeUi test_coop_resume_ui.cpp)
# F26 — forma automática no CanvasWidget real (tempo dos eventos, histórico de dois passos).
draw_suite_test(test_suite_ui AutoShapeUi test_auto_shape_ui.cpp)
# Forma automática com pincel gigante: redesenho em fatias, com a janela livre e o mesmo documento.
draw_suite_test(test_suite_ui AutoShapeRedraw test_auto_shape_redraw.cpp)
draw_suite_test(test_suite_ui PenButtonsUi test_pen_buttons_ui.cpp)
# F36c: Ctrl+Alt + arrastar muda tamanho e densidade do pincel.
draw_suite_test(test_suite_ui BrushDragUi test_brush_drag_ui.cpp)
# Partes do pincel (Estabilizador, Básico, Mais) em painéis próprios: fábrica, abas, menu, TAB e
# reabrir o programa.
draw_suite_test(test_suite_ui ToolPanelDocksUi test_tool_panel_docks_ui.cpp)
# Cores recentes: quais cores entram (roda, sliders, hexadecimal, pintar) e o painel que se move.
draw_suite_test(test_suite_ui RecentColorsUi test_recent_colors_ui.cpp)
# Painel de histórico: passos, grupos, ir até um passo, documentos, sala entre duas janelas.
draw_suite_test(test_suite_ui HistoryPanelUi test_history_panel_ui.cpp)
# F67: janela montada por zonas (DRAW_INTERFACE). Sem pedido nada muda; as quatro de fábrica montam e
# desenham; bordas, Tab, arquivo .interface; o arranjo de painéis gravado volta intacto. Barra do Estúdio
# (estabilizador, muitas abas) e altura das colunas soltas.
draw_suite_test(test_suite_ui InterfaceZonesUi test_interface_zones_ui.cpp)
# F67: o pincel em uso na barra, a janelinha de trocar (traço, busca, estrela) e os favoritos à mão.
draw_suite_test(test_suite_ui InterfaceBrushUi test_interface_brush_ui.cpp)
# F67: favoritos embaixo das ferramentas nas zonas: marcar, usar, ordenar, tirar e a tecla de cada um.
draw_suite_test(test_suite_ui InterfaceFavoritesUi test_interface_favorites_ui.cpp)
# F67: retoques das barras: + ao lado das abas, claro/escuro sem perder o tema da pessoa, frase do
# estabilizador, pressão/simetria/guia e Ctrl+Alt+Home.
draw_suite_test(test_suite_ui InterfaceTouchesUi test_interface_touches_ui.cpp)
# F67: a Clássico por zonas no nível da janela de sempre: espaço do desenho, nada cortado, fechar e reabrir
# painel no lugar, a lista Layout trocando e guardando interfaces, telas HD e menores nas quatro, e a volta
# depois de fechar o programa.
draw_suite_test(test_suite_ui InterfaceClassicUi test_interface_classic_ui.cpp)
# F67: o canvas solto numa janela nas quatro interfaces: solta, desenha, reencaixa no lugar, Tab, troca de
# interface com ele fora, dois desenhos e reabrir solto.
draw_suite_test(test_suite_ui InterfaceFloatingCanvasUi test_interface_floating_canvas_ui.cpp)
# F67: voltar aos painéis encaixados com o DRAW aberto: a janela fica igual à de antes, ponto por ponto,
# depois de cada interface, com o arranjo da pessoa, o canvas solto e o Tab.
draw_suite_test(test_suite_ui InterfaceReturnUi test_interface_return_ui.cpp)
# F67: a barra muda com a ferramenta: o que não serve some e entram as opções dela, iguais às do painel.
draw_suite_test(test_suite_ui InterfaceToolBarUi test_interface_tool_bar_ui.cpp)
# F67: Pincéis, Camadas e Cor limpos nas zonas: traço na gaveta, tamanhos prontos, travas em botões, abas num trilho.
draw_suite_test(test_suite_ui InterfaceCleanPanelsUi test_interface_clean_panels_ui.cpp)
# F67: o alfinete que prende e solta gavetas e barras (gaveta, coluna fixa, borda, Tab) e o que fica salvo.
draw_suite_test(test_suite_ui InterfacePinUi test_interface_pin_ui.cpp)
# F67: o Criador de interface: montar arrastando, abas, Conferência, temas, testar, usar e arquivos.
draw_suite_test(test_suite_ui InterfaceCreatorUi test_interface_creator_ui.cpp)
# F67: o DRAW aberto obedece ao Criador (outro processo): usar, salvar a que está em uso, canal que cai.
draw_suite_test(test_suite_ui InterfaceCreatorLinkUi test_interface_creator_link_ui.cpp)
# F67: as cores da interface no DRAW: opção, prévia, Criador ao mesmo tempo, e o draw.theme da pessoa intacto.
draw_suite_test(test_suite_ui InterfaceColorsUi test_interface_colors_ui.cpp)
# F67: escolher a interface nas Preferências: lembra, troca com a janela aberta e volta aos painéis.
draw_suite_test(test_suite_ui InterfaceChoiceUi test_interface_choice_ui.cpp)
# F67: painéis móveis nas zonas: arrastar, juntar em abas, janelinhas, tamanhos, e o arranjo lembrado.
draw_suite_test(test_suite_ui InterfacePanelsUi test_interface_panels_ui.cpp)
# F67: a ordem das abas muda puxando o nome (caixas, janela separada e Cor), e o que saiu da Cor volta para dentro.
draw_suite_test(test_suite_ui InterfaceTabOrderUi test_interface_tab_order_ui.cpp)
# F67: painéis móveis fora do caminho feliz: centenas de mudanças ao acaso sem perder nem repetir painel,
# outro botão no meio do arrasto, foco perdido, modo recolhido, janela menor, janela separada ao reabrir.
draw_suite_test(test_suite_ui InterfaceStressUi test_interface_stress_ui.cpp)
# Tema: trocar com o DRAW aberto dá a mesma tela que abrir já nele, pixel a pixel; contraste dos prontos.
draw_suite_test(test_suite_ui ThemeLiveUi test_theme_live_ui.cpp)
# Boas-vindas: quando aparece, os quatro passos, idioma e tema na hora, desistir devolve tudo.
draw_suite_test(test_suite_ui WelcomeUi test_welcome_ui.cpp)
# F49: curva de pressão da caneta (modelo, settings.bin, página e traço na janela real).
draw_suite_test(test_suite_ui PressureCurveUi test_pressure_curve_ui.cpp)
# F41c/F41d: régua reta e guias de perspectiva (modelo, ferramenta Régua e traço encaixado).
draw_suite_test(test_suite_ui GuideUi test_guide_ui.cpp)
# F41d/F41g: régua em elipse e em curva (caminho, gesto, traço sem cortar por dentro, gravação e sala) e
# várias réguas ao mesmo tempo (a mais próxima do começo, escolher e excluir).
draw_suite_test(test_suite_ui GuidePathUi test_guide_path_ui.cpp)
# F41h/F41i: réguas, linhas-guia, encaixe e margens da folha na janela real, com mouse e caneta.
draw_suite_test(test_suite_ui SheetGuidesUi test_sheet_guides_ui.cpp)
# F22b: ferramenta Liquify na janela real (sessão, aplicar/cancelar, desfazer, travas e painel).
draw_suite_test(test_suite_ui LiquifyUi test_liquify_ui.cpp)
# F54: ferramenta Formas na janela real (contorno, preenchimento, gesto, pincel, simetria, sala).
draw_suite_test(test_suite_ui ShapeUi test_shape_ui.cpp)
# F55: o editor de degradê e a ferramenta na janela real.
draw_suite_test(test_suite_ui GradientUi test_gradient_ui.cpp)
# F41e/F41g: simetria do traço (espelho, quatro cantos, radial, linhas soltas) contra os traços feitos um a um.
draw_suite_test(test_suite_ui SymmetryUi test_symmetry_ui.cpp)
# F65: "Não atravessar as linhas" no painel (todos os pincéis; Formas ignora), à mão livre e com Shift, num passo de desfazer.
draw_suite_test(test_suite_ui StrokeAreaUi test_stroke_area_ui.cpp)
# F25: máscara de camada na janela real (pintar nela, mover, simetria, aplicar).
draw_suite_test(test_suite_ui LayerMaskUi test_layer_mask_ui.cpp)
# F21b/F21c/F21d — editor de pincel (parâmetros do catálogo, teste fiel, ponta e textura desenhadas).
draw_suite_test(test_suite_ui BrushEditor test_brush_editor.cpp)

# --- Vista pela placa de vídeo (F64a, BETA) ---
# Os testes que olham a tela rodam de novo com a placa desenhando a vista (`<Nome>.Gpu`).
# Ficam de fora os que medem tempo (StrokeQueueUi, HeavyStrokePresent): no modo da placa cada
# repintura do traço custa ~0,5 ms em vez de ~0,07 ms, o traço leve de 40 eventos passa dos 16 ms do
# tique de alcance e a contagem exata de pontos do teste muda sem que a tela esteja errada.
draw_suite_gpu_variant(test_suite_ui
    GpuView StrokeRepaint GroupOutlineRepaint CursorRingRegion UiInteractions CanvasReorientUi
    TransformFrameZoom ViewGrayscale LineworkUi GroupGesturesUi SheetGuidesUi InterfaceChoiceUi InterfacePanelsUi
    ThemeLiveUi)
