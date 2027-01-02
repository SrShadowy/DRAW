# test_suite_engine: motor puro (sem Qt). Um bloco por conjunto; a ordem dentro do conjunto é a
# ordem em que os testes rodam.

# --- CanvasEngine ---
draw_suite_member(test_suite_engine CanvasEngine EngineHeadless test_engine_headless.cpp)
draw_suite_member(test_suite_engine CanvasEngine ViewState test_view_state.cpp)
draw_suite_member(test_suite_engine CanvasEngine CanvasRecoveryHistory test_canvas_recovery_history.cpp)
# F44 — tamanho do canvas: crescer/diminuir com âncora, DPI, máscara, umidade, seleção, Linework
# e o snapshot de um passo de desfazer.
draw_suite_member(test_suite_engine CanvasEngine CanvasResize test_canvas_resize.cpp)
draw_suite_member(test_suite_engine CanvasEngine CanvasReorient test_canvas_reorient.cpp)
# F41h/F41i: encaixe, margens em mm pelo DPI, linhas que seguem a folha e o anexo do settings.bin.
draw_suite_member(test_suite_engine CanvasEngine SheetGuides test_sheet_guides.cpp)
draw_suite_member(test_suite_engine CanvasEngine Filters test_filters.cpp)
# F65: a borracha e todos os pincéis param nas linhas da camada de referência, com fechar vãos; desligada, pixels iguais aos de sempre.
draw_suite_member(test_suite_engine BrushStrokeEngine StrokeArea test_stroke_area.cpp)
draw_suite_member(test_suite_engine CanvasEngine WandCropUndo test_wand_crop_undo.cpp)
draw_suite_member(test_suite_engine CanvasEngine CanvasSnapshot test_canvas_snapshot.cpp)
draw_suite_member(test_suite_engine CanvasEngine MemoryReserve test_memory_reserve.cpp)
draw_suite_member(test_suite_engine CanvasEngine ThreadScratch test_thread_scratch.cpp)

# --- LayersEngine ---
# F25 — máscara de camada: compositor, criar/excluir/aplicar, desfazer e .draw.
draw_suite_member(test_suite_engine LayersEngine LayerMask test_layer_mask.cpp)
draw_suite_member(test_suite_engine LayersEngine FolderMask test_folder_mask.cpp)
draw_suite_member(test_suite_engine LayersEngine LayerSandwich test_layer_sandwich.cpp)
# F38/F39a — grupos aninhados (visibilidade e opacidade pela cadeia) e alvos de mover/transformar.
draw_suite_member(test_suite_engine LayersEngine LayerTree test_layer_tree.cpp)
# Contorno de grupo: efeito vivo no compositor, desfazer, .draw e coop.
draw_suite_member(test_suite_engine LayersEngine GroupBorder test_group_border.cpp)
draw_suite_member(test_suite_engine LayersEngine IsolatedFolder test_isolated_folder.cpp)
draw_suite_member(test_suite_engine LayersEngine ClipToFolder test_clip_to_folder.cpp)
# F52 — Mesclar visíveis e Achatar imagem (mesma imagem do compositor, um passo de desfazer).
draw_suite_member(test_suite_engine LayersEngine LayerMerge test_layer_merge.cpp)
# F22a — liquify (núcleo): campo de deslocamento, pincel, reamostragem e a sessão em uma ou mais
# camadas (aplicar, cancelar, um passo de desfazer, máscara e umidade juntas).
draw_suite_member(test_suite_engine LayersEngine Liquify test_liquify.cpp)

# --- BrushStrokeEngine ---
# Caneta e borracha de seleção: o traço de borda dura vira seleção (núcleo).
draw_suite_member(test_suite_engine BrushStrokeEngine SelectionStroke test_selection_stroke.cpp)
# Carimbo grande do modo Cor fixado por hash (miolo de ladrilhos inteiros e borda esfumada).
draw_suite_member(test_suite_engine BrushStrokeEngine LargeDabGolden test_large_dab_golden.cpp)
draw_suite_member(test_suite_engine BrushStrokeEngine DabCapabilities test_dab_capabilities.cpp)
# Dedo, óleo e pincel de tinta gigantes sobre folha menor que o patch da ponta, fixados por hash.
draw_suite_member(test_suite_engine BrushStrokeEngine GiantSmudgeGolden test_giant_smudge_golden.cpp)
# Dedo e Desfoque sobre área vazia: sem ladrilho novo nem trabalho à toa; resto fixado por hash.
draw_suite_member(test_suite_engine BrushStrokeEngine EmptyAreaStamp test_empty_area_stamp.cpp)
draw_suite_member(test_suite_engine BrushStrokeEngine SmudgeDirection test_smudge_direction.cpp)
draw_suite_member(test_suite_engine BrushStrokeEngine Bristles test_bristles.cpp)
# Contorno do traço: cor própria, borda dura/suave, desligado = traço idêntico e preset round-trip.
draw_suite_member(test_suite_engine BrushStrokeEngine BorderStroke test_border_stroke.cpp)
# F17 — variacao de carimbo: sorteio reproduzivel (I8), espalhamento/spray/tamanho/opacidade/rotacao,
# ponta animada, desligado = traco identico, e o round-trip no draw_brushes.json.
draw_suite_member(test_suite_engine BrushStrokeEngine DabVariation test_dab_variation.cpp)
# F18 — modo Sketch: ligacoes entre passadas, ponta nao carimbada, raio, densidade reproduzivel, JSON.
draw_suite_member(test_suite_engine BrushStrokeEngine SketchMode test_sketch_mode.cpp)
# F19 — textura de padrao (presa ao canvas, multiplicar/subtrair, forca pela pressao) e airbrush
# pelo tempo do evento.
draw_suite_member(test_suite_engine BrushStrokeEngine BrushTexture test_brush_texture.cpp)
# F26 — forma automática (motor): tempo parado e reconhecimento.
draw_suite_member(test_suite_engine BrushStrokeEngine AutoShape test_auto_shape.cpp)

# --- LineworkEngine ---
draw_suite_member(test_suite_engine LineworkEngine LineworkModel test_linework_model.cpp)
draw_suite_member(test_suite_engine LineworkEngine LineworkIO test_linework_io.cpp)
set_property(SOURCE test_linework_io.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    DRAW_TEST_TMP_PREFIX="io"
)
draw_suite_member(test_suite_engine LineworkEngine LineworkIORobustness test_linework_io_robustness.cpp)
set_property(SOURCE test_linework_io_robustness.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_TMP_PREFIX="rob"
)
draw_suite_member(test_suite_engine LineworkEngine LineworkEditing test_linework_editing.cpp)
draw_suite_member(test_suite_engine LineworkEngine LineworkHistory test_linework_history.cpp)
# Corte em qualquer ponto, borracha só onde passar e nó no meio da linha, sem mudar a forma do traço.
draw_suite_member(test_suite_engine LineworkEngine LineworkCut test_linework_cut.cpp)

# --- BlendRows ---
# Mesclagem Normal em SSE2: igual à conta de referência, bit a bit.
draw_suite_member(test_suite_engine BlendRows BlendRowNormal test_blend_row_normal.cpp)
# Demais modos em SSE2 e linha preparada (máscara, recorte, cor de camada): iguais à referência.
draw_suite_member(test_suite_engine BlendRows BlendRowModes test_blend_row_modes.cpp)

# --- FileReaders ---
# Importar pincel .abr (SPEC-005). Nivel puro: leitor em io/, vetores sintetizados, toda truncagem.
draw_suite_member(test_suite_engine FileReaders AbrReader test_abr_reader.cpp)
# SPEC-006 — pontas do GIMP/Krita (.gbr/.gih) e presets do Krita (.kpp). Nivel puro.
draw_suite_member(test_suite_engine FileReaders GbrReader test_gbr_reader.cpp)
# SPEC-006 §6 — leitor zip minimo (stored/deflate, CRC, limites) para o .bundle do Krita.
draw_suite_member(test_suite_engine FileReaders ZipReader test_zip_reader.cpp)
# F24 — abertura de documentos .psd (Photoshop) e .kra (Krita).
draw_suite_member(test_suite_engine FileReaders PsdReader test_psd_reader.cpp)
draw_suite_member(test_suite_engine FileReaders PsdWriter test_psd_writer.cpp)
# F42c — exportar PDF: índice do arquivo, pixels iguais aos do desenho, página, margem e uma página por camada.
draw_suite_member(test_suite_engine FileReaders PdfWriter test_pdf_writer.cpp)
draw_suite_member(test_suite_engine FileReaders KraReader test_kra_reader.cpp)
draw_suite_member(test_suite_engine FileReaders HostileFiles test_hostile_files.cpp)
set_property(SOURCE test_kra_reader.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
)
# Gravação em segundo plano do layout, dos perfis e das preferências: ordem, troca e fechamento.
draw_suite_member(test_suite_engine FileReaders BackgroundSave test_background_save.cpp)

# --- Queda do programa ---
# O motivo da queda vai para o log. Processo próprio: o teste se chama de novo e cai de propósito.
draw_suite_test(test_suite_engine CrashLog test_crash_log.cpp)
# Processo próprio: abre e fecha o Logger do programa inteiro.
draw_suite_test(test_suite_engine LogRotation test_log_rotation.cpp)

# --- BrushEditorEngine ---
# Editor de pincel, motor dos blocos (cada um leva centésimos de segundo; uma entrada só no CTest):
#   Ribbon — bloco 7, fita (imagem dobrada ao longo do traço);
#   TextureProcedural — bloco 2, textura: deslocamento, por carimbo, procedurais, receita no JSON;
#   TipProcedural — bloco 3, ponta procedural (forma, pontas, densidade, quadros, receita no JSON);
#   ColorJitter — bloco 4, variação de cor por carimbo ou por traço;
#   Sensors — bloco 5, sensores com curva (entradas, alvos, JSON);
#   BrushFile — F21c, um pincel num .drawbrush;
#   ColorBlendPixel — a mistura por pixel em SSE2 dá os mesmos bytes da conta de referência.
#   BrushStore — F21i, um .drawbrush por pincel, ordem da paleta e migração do JSON antigo.
#   BrushPack — F21i, pacote .drawbrushes (vários pincéis num fluxo zlib).
#   AssetsLibrary — F40d, biblioteca de texturas e paletas nomeadas (arquivo, pasta, ids).
#   AssetsPack — F40f, pacote .drawassets (pincéis, texturas e paletas num fluxo zlib).
draw_suite_group(test_suite_engine BrushEditorEngine
    Ribbon test_ribbon.cpp
    TextureProcedural test_texture_procedural.cpp
    TipProcedural test_tip_procedural.cpp
    ColorJitter test_color_jitter.cpp
    TransparentColor test_transparent_color.cpp
    ColorBlendPixel test_color_blend_pixel.cpp
    Sensors test_sensors.cpp
    BrushFile test_brush_file.cpp
    BrushStore test_brush_store.cpp
    BrushPack test_brush_pack.cpp
    AssetsLibrary test_assets_library.cpp
    AssetsPack test_assets_pack.cpp)

# --- Entrada própria no CTest (processo próprio) ---
draw_suite_test(test_suite_engine SmudgeMix test_smudge_mix.cpp)
draw_suite_test(test_suite_engine DrawIOBuffer test_draw_io_buffer.cpp)
set_property(SOURCE test_draw_io_buffer.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    DRAW_TEST_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    DRAW_TEST_TMP_PREFIX="buffer"
)
