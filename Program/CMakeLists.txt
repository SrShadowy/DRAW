cmake_minimum_required(VERSION 3.16)

project(DRAW VERSION 0.2.24 LANGUAGES CXX)
if (WIN32)
    enable_language(RC)
endif()

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/forms)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Otimizações de desempenho e flags de compilação
# standard : sem -march (herda o default do compilador; no MinGW do Qt = nocona/SSE3)
# baseline : x86-64 puro (SSE2), piso da ABI 64-bit; nenhuma instrucao SSE3+
# sse4     : x86-64-v2 (SSE4.2/POPCNT)
# avx2     : x86-64-v3 (AVX2/FMA/BMI2)
# native   : -march=native (NAO distribuir: depende da CPU que compilou)
set(DRAW_ARCH_TARGET "standard" CACHE STRING "Arquitetura alvo: standard, baseline, sse4, avx2, native")

if (MSVC)
    add_compile_options(/O2 /Oi /Ot /W3)
    # MSVC x64 ja usa SSE2 como piso; /arch so sobe o teto.
    if (DRAW_ARCH_TARGET STREQUAL "avx2" OR DRAW_ENABLE_NATIVE_ARCH)
        add_compile_options(/arch:AVX2)
    endif()
else()
    add_compile_options(-O3 -Wall -Wextra -Wno-unused-parameter)
    if (DRAW_ARCH_TARGET STREQUAL "avx2")
        add_compile_options(-march=x86-64-v3)
    elseif (DRAW_ARCH_TARGET STREQUAL "sse4")
        add_compile_options(-march=x86-64-v2)
    elseif (DRAW_ARCH_TARGET STREQUAL "baseline")
        # Piso da ABI x86-64: garante ausencia de SSE3/SSSE3/SSE4/AVX mesmo que o
        # compilador tenha sido construido com -march mais alto (nocona no MinGW do Qt).
        add_compile_options(-march=x86-64)
    elseif (DRAW_ARCH_TARGET STREQUAL "native" OR DRAW_ENABLE_NATIVE_ARCH)
        add_compile_options(-march=native)
    endif()
endif()

find_package(QT NAMES Qt6 REQUIRED COMPONENTS Widgets Network Svg)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Svg)
if (WIN32)
    # WinTab (F59): QWindowsApplication vem do pacote privado do módulo Gui, que o Qt instala à
    # parte. O Qt oficial o traz; se faltar, o DRAW compila sem a opção (wintab_support vira no-op).
    find_package(Qt6 QUIET COMPONENTS GuiPrivate)
endif()
find_package(OpenMP)
if (OpenMP_CXX_FOUND)
    add_compile_options(${OpenMP_CXX_FLAGS})
endif()
# Suporte a ZLIB: no MinGW/Windows, zlib reside frequentemente no sysroot do compilador (x86_64-w64-mingw32)
if (MINGW)
    get_filename_component(_MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(_MINGW_ROOT_DIR "${_MINGW_BIN_DIR}" DIRECTORY)
    set(_MINGW_SYSROOT "${_MINGW_ROOT_DIR}/x86_64-w64-mingw32")
    if (EXISTS "${_MINGW_SYSROOT}/include/zlib.h")
        list(APPEND CMAKE_PREFIX_PATH "${_MINGW_SYSROOT}")
        set(ZLIB_ROOT "${_MINGW_SYSROOT}")
        if (NOT ZLIB_INCLUDE_DIR OR ZLIB_INCLUDE_DIR MATCHES "-NOTFOUND")
            set(ZLIB_INCLUDE_DIR "${_MINGW_SYSROOT}/include" CACHE PATH "Caminho dos headers do Zlib" FORCE)
        endif()
        if (NOT ZLIB_LIBRARY OR ZLIB_LIBRARY MATCHES "-NOTFOUND" OR ZLIB_LIBRARY_RELEASE MATCHES "-NOTFOUND")
            set(ZLIB_LIBRARY "${_MINGW_SYSROOT}/lib/libz.a" CACHE FILEPATH "Biblioteca Zlib" FORCE)
            set(ZLIB_LIBRARY_RELEASE "${_MINGW_SYSROOT}/lib/libz.a" CACHE FILEPATH "Biblioteca Zlib Release" FORCE)
        endif()
    endif()
endif()
find_package(ZLIB REQUIRED)

# Módulos do Motor C++20 Puro (Clean Architecture)
set(ENGINE_SOURCES
    src/core/tile.cpp
    src/core/sparse_grid.cpp
    src/core/canvas_grid_ops.cpp
    src/core/canvas_snapshot.cpp
    src/core/canvas.cpp
    src/core/canvas_resize.cpp
    src/core/selection.cpp
    src/core/selection_history.cpp
    src/core/selection_combine.cpp
    src/core/selection_outline.cpp
    src/core/selection_morph.cpp
    src/core/selection_stroke.cpp
    src/core/linework_model.cpp
    src/core/linework_spline.cpp
    src/core/linework_rasterizer.cpp
    src/core/linework_history.cpp
    src/core/linework_editing.cpp
    src/core/history_operations.cpp
    src/core/history_manager.cpp
    src/core/document_transaction.cpp
    src/core/document_transaction_mask.cpp
    src/core/layer_mask.cpp
    src/core/layer_tree.cpp
    src/core/wet_paint_dry.cpp
    src/core/logger.cpp
    src/brush/stabilizer.cpp
    src/brush/interpolator.cpp
    src/brush/brush_tip.cpp
    src/brush/brush_default_presets.cpp
    src/brush/brush_param_catalog.cpp
    src/brush/stroke_auto_shape.cpp
    src/brush/stroke_auto_shape_polygon.cpp
    src/brush/brush_preset_json.cpp
    src/brush/brush_recipe_json.cpp
    src/brush/mini_json.cpp
    src/brush/brush_dab_variation.cpp
    src/brush/brush_engine_sketch.cpp
    src/brush/brush_engine_ribbon.cpp
    src/brush/brush_engine_color.cpp
    src/brush/brush_pattern_generators.cpp
    src/brush/brush_texture_generators.cpp
    src/brush/brush_tip_generators.cpp
    src/brush/color_jitter.cpp
    src/brush/brush_sensors.cpp
    src/brush/pressure_curve.cpp
    src/brush/brush_engine_sensors.cpp
    src/brush/brush_manager.cpp
    src/brush/brush_ink_dynamics.cpp
    src/brush/brush_engine.cpp
    src/brush/brush_engine_bristles.cpp
    src/brush/brush_engine_smudge.cpp
    src/brush/brush_tile_stamper.cpp
    src/brush/brush_tile_stamper_interior.cpp
    src/brush/brush_tile_stamper_color_blend.cpp
    src/brush/brush_tile_stamper_ordered.cpp
    src/brush/smudge_mix_stamp.cpp
    src/brush/brush_wet_paint.cpp
    src/brush/brush_tile_stamper_modes.cpp
    src/brush/brush_tile_stamper_fx.cpp
    src/brush/brush_tile_stamper_mix.cpp
    src/brush/smudge_source.cpp
    src/brush/smudge_mix.cpp
    src/brush/smudge_tip_mix.cpp
    src/brush/color_mix.cpp
    src/brush/brush_builtin_tips.cpp
    src/brush/stroke_session.cpp
    src/render/tile_pixel_convert.cpp
    src/render/renderer.cpp
    src/render/layer_merge.cpp
    src/render/renderer_partial.cpp
    src/render/renderer_tile.cpp
    src/render/blend_row_normal.cpp
    src/render/blend_row_source.cpp
    src/render/blend_row_separable.cpp
    src/render/blend_row_recolor.cpp
    src/render/tile_compositor_pool.cpp
    src/render/tile_projection_cache.cpp
    src/render/bench_runner.cpp

    src/io/sai2_dpcm_codec.cpp
    src/io/sai2_tile_decoder.cpp
    src/io/sai2_reader.cpp
    src/io/sai1_reader.cpp
    src/io/psd_channel_decoder.cpp
    src/io/psd_layer_parser.cpp
    src/io/psd_reader.cpp
    src/io/psd_writer.cpp
    src/io/psd_layer_writer.cpp
    src/io/psd_layer_record_writer.cpp
    src/io/mapped_file.cpp
    src/io/kra_tile_decoder.cpp
    src/io/kra_reader.cpp
    src/io/file_manager.cpp
    src/io/draw_io.cpp
    src/io/draw_io_linework.cpp
    src/io/draw_io_tiles.cpp
    src/io/draw_io_wet.cpp
    src/io/sai2_writer.cpp
    src/io/raster_image_codec.cpp
    src/io/image_exporter.cpp
    src/io/atomic_file.cpp
    src/io/brush_file.cpp
    src/io/brush_pack.cpp
    src/io/brush_manager_disk.cpp
    src/io/brush_store.cpp
    src/io/brush_state_store.cpp
    src/io/brush_state_maintenance.cpp
    src/io/layout_state_io.cpp
    src/io/user_settings_io.cpp
    src/io/user_settings_shortcuts_io.cpp
    src/io/user_settings_bucket_io.cpp
    src/io/user_settings_palette_io.cpp
    src/io/user_settings_shape_io.cpp
    src/io/user_settings_update_io.cpp
    src/io/user_settings_input_io.cpp
    src/io/user_settings_color_io.cpp
    src/io/user_settings_recent_io.cpp
    src/io/user_settings_pressure_io.cpp
    src/io/workspace_profile_io.cpp
    src/io/abr_reader.cpp
    src/io/utf16_text.cpp
    src/io/gbr_reader.cpp
    src/io/zip_reader.cpp

    src/filters/filter_math.cpp
    src/filters/filter_runner.cpp
)

# Sistema Modular de Temas (Núcleo, Campos Visuais e Exclusivos do Projeto)
set(THEME_SOURCES
    src/ui/theme/theme_presets.cpp
    src/ui/theme/theme.cpp
    src/ui/theme/theme_schema_validation.cpp
    src/ui/theme/theme_palette_codec.cpp
    src/ui/theme/theme_metrics_codec.cpp
    src/ui/theme/theme_project_metrics_codec.cpp
    src/ui/theme/theme_storage.cpp
    src/ui/theme/fields/window_field.cpp
    src/ui/theme/fields/menu_field.cpp
    src/ui/theme/fields/dock_field.cpp
    src/ui/theme/fields/button_field.cpp
    src/ui/theme/fields/input_field.cpp
    src/ui/theme/fields/slider_field.cpp
    src/ui/theme/fields/tab_field.cpp
    src/ui/theme/fields/statusbar_field.cpp
    src/ui/theme/fields/scrollbar_field.cpp
    src/ui/theme/fields/list_field.cpp
    src/ui/theme/fields/tooltip_field.cpp
    src/ui/theme/project/about_modal_theme.cpp
    src/ui/theme/project/filter_modal_theme.cpp
    src/ui/theme/project/brush_settings_modal_theme.cpp
    src/ui/theme/project/log_viewer_modal_theme.cpp
    src/ui/theme/project/new_canvas_modal_theme.cpp
    src/ui/theme/project/layer_panel_theme.cpp
    src/ui/theme/project/tool_panel_theme.cpp
    src/ui/theme/project/workspace_widgets_theme.cpp
)

# Componentes da Interface Qt 6 Widgets
set(UI_SOURCES
    src/ui/document/autosave_manager.cpp
    src/ui/color/scratchpad.cpp
    src/ui/tool_panels/tool_palette.cpp
    src/ui/brush/brush_icon_factory.cpp
    src/ui/tool_panels/linework_tool_icons.cpp
    src/ui/brush/brush_cell_widget.cpp
    src/ui/brush/brush_palette_widget.cpp
    src/ui/brush/brush_palette_filter.cpp
    src/ui/brush/brush_palette_grid.cpp
    src/ui/brush/brush_export.cpp
    src/ui/brush/brush_palette_names.cpp
    src/ui/brush/brush_test_pad_widget.cpp
    src/ui/brush/brush_settings_dialog.cpp
    src/ui/brush/brush_settings_dialog_extras.cpp
    src/ui/brush/brush_editor_dialog.cpp
    src/ui/brush/brush_param_form.cpp
    src/ui/brush/brush_preview_canvas.cpp
    src/ui/brush/brush_stroke_thumbnail.cpp
    src/ui/brush/brush_mask_editor.cpp
    src/ui/brush/brush_mask_panel.cpp
    src/ui/brush/brush_mask_png.cpp
    src/ui/brush/brush_selection_source.cpp
    src/ui/brush/brush_texture_recipe_form.cpp
    src/ui/brush/brush_tip_recipe_form.cpp
    src/ui/brush/brush_curve_editor.cpp
    src/ui/brush/brush_sensors_form.cpp
    src/ui/forms/brush_editor_dialog.ui
    src/ui/forms/brush_mask_panel.ui
    src/ui/forms/brush_texture_recipe.ui
    src/ui/forms/brush_tip_recipe.ui
    src/ui/forms/brush_sensors_form.ui
    src/ui/brush/brush_texture_qt.cpp
    src/ui/tool_panels/tool_panel_mix.cpp
    src/ui/tool_panels/tool_panel_bucket.cpp
    src/ui/tool_panels/tool_panel_guide.cpp
    src/ui/tool_panels/tool_panel_visibility.cpp
    src/ui/workspace/window_layout_builder.cpp
    src/ui/canvas/floating_canvas_host.cpp
    src/ui/canvas/floating_canvas_controller.cpp
    src/ui/canvas/canvas_snapshot_view.cpp
    src/ui/document/doc_tab_bar.cpp
    src/ui/workspace/window_layout_persistence.cpp
    src/ui/workspace/workspace_layout_store.cpp
    src/ui/workspace/user_settings_store.cpp
    src/ui/workspace/workspace_profile_store.cpp
    src/ui/workspace/workspace_profiles_ui.cpp
    src/ui/preferences/preferences_dialog.cpp
    src/ui/forms/preferences_dialog.ui
    src/ui/document/document_controller.cpp
    src/ui/document/save_format_warnings.cpp
    src/ui/document/document_resize.cpp
    src/ui/layers/layer_property_bar.cpp
    src/ui/layers/layer_row_builder.cpp
    src/ui/layers/layer_row_menu.cpp
    src/ui/layers/layer_thumbnail_service.cpp
    src/ui/layers/layer_action_handler.cpp
    src/ui/layers/layer_reorder_handler.cpp
    src/ui/layers/layer_batch_actions.cpp
    src/ui/layers/layer_mask_actions.cpp
    src/ui/layers/layer_selection_state.cpp
    src/ui/layers/layer_clipboard.cpp
    src/ui/canvas/canvas_widget.cpp
    src/ui/canvas/canvas_widget_commands.cpp
    src/ui/canvas/canvas_stroke_handler.cpp
    src/ui/canvas/canvas_cursor_region.cpp
    src/ui/canvas/canvas_overlay_renderer.cpp
    src/ui/canvas/canvas_content_painter.cpp
    src/ui/canvas/canvas_viewport_cache.cpp
    src/ui/canvas/canvas_perf_monitor.cpp
    src/ui/canvas/canvas_render_handler.cpp
    src/ui/canvas/canvas_linework_handler.cpp
    src/ui/canvas/canvas_linework_overlay.cpp
    src/ui/canvas/canvas_key_handler.cpp
    src/ui/canvas/canvas_pointer_handler.cpp
    src/ui/canvas/canvas_input_filter.cpp
    src/ui/canvas/canvas_tool_dispatcher.cpp
    src/ui/canvas/canvas_bucket_handler.cpp
    src/ui/canvas/canvas_auto_shape_handler.cpp
    src/ui/canvas/canvas_brush_drag_handler.cpp
    src/ui/canvas/canvas_guide_handler.cpp
    src/ui/canvas/canvas_symmetry_handler.cpp
    src/ui/canvas/canvas_navigation_handler.cpp
    src/ui/canvas/selection_cursor.cpp
    src/ui/canvas/canvas_selection_handler.cpp
    src/ui/canvas/canvas_selection_targets.cpp
    src/ui/canvas/canvas_selection_preview.cpp
    src/ui/canvas/canvas_selection_morph.cpp
    src/ui/canvas/canvas_selection_history.cpp
    src/ui/canvas/canvas_resize_handler.cpp
    src/ui/canvas/canvas_drop_handler.cpp
    src/ui/shortcuts/keymap_manager.cpp
    src/ui/shortcuts/shortcut_actions.cpp
    src/ui/shortcuts/shortcut_registry.cpp
    src/ui/preferences/shortcuts_preferences_page.cpp
    src/ui/preferences/input_preferences_page.cpp
    src/ui/preferences/pressure_preferences_page.cpp
    src/ui/preferences/pressure_test_pad.cpp
    src/ui/preferences/theme_preview_session.cpp
    src/ui/preferences/theme_editor_page.cpp
    src/ui/preferences/theme_editor_support.cpp
    src/ui/main_window/menu_builder.cpp
    src/ui/main_window/recent_files_menu.cpp
    src/ui/color/color_wheel_widget.cpp
    src/ui/color/color_wheel_geometry.cpp
    src/ui/color/color_wheel_paint.cpp
    src/ui/color/color_wheel_shapes.cpp
    src/ui/color/color_sliders_widget.cpp
    src/ui/color/scratchpad_widget.cpp
    src/ui/tool_panels/tool_panel_sections.cpp
    src/ui/tool_panels/slider_value_edit.cpp
    src/ui/tool_panels/tool_panel_size_input.cpp
    src/ui/tool_panels/tool_panel_state_sync.cpp
    src/ui/tool_panels/tool_panel_widget.cpp
    src/ui/tool_panels/tool_panel_linework_mode.cpp
    src/ui/tool_panels/tool_panel_selection_memory.cpp
    src/ui/layers/layer_panel_widget.cpp
    src/ui/layers/layer_panel_history.cpp
    src/ui/layers/layer_panel_toolbar.cpp
    src/ui/canvas/navigator_widget.cpp
    src/ui/tool_panels/quick_bar_widget.cpp
    src/ui/canvas/selection_launcher_widget.cpp
    src/ui/dialogs/new_canvas_dialog.cpp
    src/ui/dialogs/selection_morph_dialog.cpp
    src/ui/common/app_appearance.cpp
    src/ui/common/app_appearance.hpp
    src/ui/common/ui_icons.cpp
    src/ui/common/windows_ink_feedback.cpp
    src/ui/common/wintab_support.cpp
    src/ui/common/ui_icons_glyphs.cpp
    src/ui/common/ui_icons_linework.cpp
    src/ui/dialogs/about_dialog.cpp
    src/ui/forms/about_dialog.ui
    src/ui/dialogs/update_checker.cpp
    src/ui/dialogs/update_checker.hpp
    src/ui/tool_panels/tool_strip_widget.cpp
    src/ui/dialogs/log_viewer_dialog.cpp
    src/ui/dialogs/brightness_contrast_dialog.cpp
    src/ui/dialogs/hue_saturation_dialog.cpp
    src/ui/dialogs/gaussian_blur_dialog.cpp
    src/ui/forms/brightness_contrast_dialog.ui
    src/ui/forms/hue_saturation_dialog.ui
    src/ui/forms/gaussian_blur_dialog.ui
    src/ui/forms/new_canvas_dialog.ui
    src/ui/forms/log_viewer_dialog.ui
    src/ui/forms/coop_host_dialog.ui
    src/ui/forms/coop_join_dialog.ui
    src/ui/canvas/canvas_busy_overlay.cpp
    src/ui/qt_bridge/qt_logger_bridge.cpp
    src/ui/qt_bridge/brush_tip_qt_adapter.cpp
    src/ui/brush/abr_brush_import.cpp
    src/ui/brush/brush_import.cpp
    src/ui/brush/kpp_brush_import.cpp
    src/ui/brush/kpp_dynamics.cpp
    src/ui/brush/bundle_brush_import.cpp
    src/ui/brush/brush_preset_icon.cpp
    src/ui/qt_bridge/qt_raster_codec.cpp
    src/ui/dialogs/reference_board.hpp
    src/ui/dialogs/reference_board.cpp
    src/ui/dialogs/reference_window.h
    src/ui/dialogs/reference_window.cpp
    src/ui/dialogs/reference_window_view.cpp
    src/ui/dialogs/reference_window_input.cpp
    src/ui/dialogs/reference_window_io.hpp
    src/ui/forms/reference_window.ui
    src/ui/color/color_palette_widget.cpp
    src/ui/canvas/canvas_display_filter.cpp
    src/ui/coop/coop_cursor_overlay.cpp
    src/ui/coop/coop_stroke_overlay.cpp
    src/ui/coop/coop_dialogs.cpp
    src/ui/coop/coop_controller.cpp
    src/ui/coop/coop_controller_edit.cpp
    src/ui/coop/coop_controller_resume.cpp
    src/ui/coop/coop_controller_identity.cpp
    src/ui/coop/coop_controller_linework.cpp
    src/ui/coop/coop_controller_paste.cpp
    src/ui/layers/layer_panel_coop.cpp
)

# Ferramentas Especializadas (Balde, Gradiente, Recorte, Seleção, Transformação)
set(TOOL_SOURCES
    src/tools/bucket_tool.cpp
    src/tools/bucket_detect.cpp
    src/tools/bucket_fill_mask.cpp
    src/tools/bucket_source.cpp
    src/tools/bucket_fill_writer.cpp
    src/tools/gradient_tool.cpp
    src/tools/crop_tool.cpp
    src/tools/selection_tool.cpp
    src/tools/transform_capture.cpp
    src/tools/transform_geometry.cpp
    src/tools/transform_overlay.cpp
    src/tools/transform_tool.cpp
    src/tools/transform_tool_group.cpp
    src/tools/move_tool.cpp
    src/tools/stroke_guide.cpp
    src/tools/stroke_symmetry.cpp
)

add_library(draw_engine STATIC
    ${ENGINE_SOURCES}
)

# Determinismo entre plataformas (F14/C0): proibir a fusao a*b+c em FMA, unica fonte de divergencia
# medida entre builds (gcc/clang com avx2: ate 30 px com delta 1). Custo medido: gcc +1,7%, clang -5,5%.
# MSVC: /fp:precise sem /fp:contract ja nao contrai (VS 2022+); fica explicito.
if (MSVC)
    target_compile_options(draw_engine PRIVATE /fp:precise)
else()
    target_compile_options(draw_engine PRIVATE -ffp-contract=off)
endif()

set_target_properties(draw_engine PROPERTIES
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

target_include_directories(draw_engine PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(draw_engine PUBLIC ZLIB::ZLIB)
if (OpenMP_CXX_FOUND)
    target_link_libraries(draw_engine PUBLIC OpenMP::OpenMP_CXX)
endif()

# Draw Coop (F14): rede. Fora do motor (G3): Qt Network so aqui e em ui/.
set(NET_SOURCES
    src/net/coop_protocol.cpp
    src/net/coop_auth.cpp
    src/net/coop_connection.cpp
    src/net/coop_session.cpp
    src/net/coop_session.hpp
    src/net/coop_host.cpp
    src/net/coop_host.hpp
    src/net/coop_host_edit.cpp
    src/net/coop_host_heartbeat.cpp
    src/net/coop_host_c4.cpp
    src/net/coop_host_layers.cpp
    src/net/coop_host_snapshot.cpp
    src/net/coop_host_resume.cpp
    src/net/coop_authority_layers.cpp
    src/net/coop_authority_linework.cpp
    src/net/coop_client_linework.cpp
    src/net/coop_host_linework.cpp
    src/net/coop_replica_linework.cpp
    src/net/coop_linework_messages.cpp
    src/net/coop_layer_edits.cpp
    src/net/coop_layer_messages.cpp
    src/net/coop_layer_tree.cpp
    src/net/coop_client.cpp
    src/net/coop_client.hpp
    src/net/coop_client_edit.cpp
    src/net/coop_client_c4.cpp
    src/net/coop_client_layers.cpp
    src/net/coop_client_resume.cpp
    src/net/coop_reliable.cpp
    src/net/coop_address.cpp
    src/net/coop_edit_messages.cpp
    src/net/coop_brush_wire.cpp
    src/net/coop_c4_messages.cpp
    src/net/coop_tiles.cpp
    src/net/coop_authority.cpp
    src/net/coop_authority_c4.cpp
    src/net/coop_replica.cpp
)

add_library(draw_net STATIC
    ${NET_SOURCES}
)
target_include_directories(draw_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(draw_net PUBLIC draw_engine Qt6::Core Qt6::Network)

# Interface inteira (janela principal, widgets, temas e ferramentas) numa biblioteca: o DRAW e os
# testes de interface ligam o MESMO codigo objeto. Antes cada teste recompilava ~265 fontes.
qt_add_library(draw_ui STATIC
    src/ui/main_window/startmain.cpp
    src/ui/main_window/startmain_documents.cpp
    src/ui/main_window/startmain_settings.cpp
    src/ui/main_window/startmain_view_modes.cpp
    src/ui/main_window/startmain_wiring.cpp
    src/ui/main_window/startmain.h
    src/ui/forms/startmain.ui
    resources/draw_resources.qrc
    ${TOOL_SOURCES}
    ${THEME_SOURCES}
    ${UI_SOURCES}
)

target_include_directories(draw_ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(draw_ui PUBLIC draw_engine draw_net Qt6::Widgets Qt6::Svg Qt6::Network)

if (WIN32 AND TARGET Qt6::GuiPrivate)
    # WinTab (F59): setWinTabEnabled vive no cabeçalho privado QWindowsApplication. Sem esse pacote
    # (Qt sem os cabeçalhos privados) a opção não é compilada e wintab_support fica no-op.
    target_link_libraries(draw_ui PRIVATE Qt6::GuiPrivate)
endif()

# F37: a versão do app vem de um lugar só (project(DRAW VERSION ...)).
target_compile_definitions(draw_ui PUBLIC DRAW_APP_VERSION="${PROJECT_VERSION}")

qt_add_executable(DRAW
    MANUAL_FINALIZATION
    main.cpp
    src/cli/app_cli_runner.cpp
)

target_link_libraries(DRAW PRIVATE draw_ui)

if (WIN32)
    set_target_properties(DRAW PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
endif()

# Manifesto do Windows (caminhos UTF-8 nas APIs estreitas). Vale para o DRAW e para cada teste: sem
# ele, std::ifstream com caminho acentuado falha. MSVC funde o .manifest; MinGW precisa do .rc.
function(draw_add_windows_manifest TARGET_NAME)
    if (MSVC)
        target_sources(${TARGET_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/resources/windows/draw.exe.manifest)
    elseif (WIN32)
        target_sources(${TARGET_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/resources/windows/draw_manifest.rc)
    endif()
endfunction()
draw_add_windows_manifest(DRAW)
# Icone e informacoes de versao (editor, produto, versao) so no DRAW.exe; os testes ficam so com o
# manifesto. Sem eles o Windows mostra um executavel anonimo, e antivirus heuristicos desconfiam.
if (WIN32)
    set(DRAW_RC_DIR ${PROJECT_SOURCE_DIR}/resources/windows)
    configure_file(${DRAW_RC_DIR}/draw_app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/draw_app.rc @ONLY)
    target_sources(DRAW PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/draw_app.rc)
endif()

qt_finalize_executable(DRAW)

# Ferramentas locais de desenvolvimento. A pasta fica fora do git (.gitignore): entra no build só
# em quem a tem.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/devtools/CMakeLists.txt")
    add_subdirectory(devtools)
endif()

if (DRAW_BUILD_TESTS)
    add_subdirectory(tests)
endif()
