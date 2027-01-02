# Interface Qt Widgets (draw_ui), um bloco por pasta. Os .ui ficam em forms/.

# main_window/: Janela principal (StartMain) e menus.
target_sources(draw_ui PRIVATE
    main_window/startmain.cpp
    main_window/startmain_documents.cpp
    main_window/startmain_emergency.cpp
    main_window/startmain_settings.cpp
    main_window/startmain_view_modes.cpp
    main_window/startmain_wiring.cpp
    main_window/startmain.h
    main_window/menu_builder.cpp
    main_window/menu_icons.cpp
    main_window/recent_files_menu.cpp
    main_window/sheet_guides_menu.cpp
    main_window/canvas_context_menu.cpp
)

# theme/: Temas: núcleo, campos visuais e temas próprios de cada janela.
target_sources(draw_ui PRIVATE
    theme/theme_presets.cpp
    theme/theme_presets_draw.cpp
    theme/live_theme.cpp
    theme/app_palette.cpp
    theme/theme.cpp
    theme/theme_schema_validation.cpp
    theme/theme_palette_codec.cpp
    theme/theme_metrics_codec.cpp
    theme/theme_project_metrics_codec.cpp
    theme/theme_storage.cpp
    theme/fields/window_field.cpp
    theme/fields/menu_field.cpp
    theme/fields/dock_field.cpp
    theme/fields/button_field.cpp
    theme/fields/input_field.cpp
    theme/fields/slider_field.cpp
    theme/fields/tab_field.cpp
    theme/fields/statusbar_field.cpp
    theme/fields/scrollbar_field.cpp
    theme/fields/list_field.cpp
    theme/fields/tooltip_field.cpp
    theme/project/about_modal_theme.cpp
    theme/project/welcome_theme.cpp
    theme/project/filter_modal_theme.cpp
    theme/project/coop_theme.cpp
    theme/project/brush_settings_modal_theme.cpp
    theme/project/log_viewer_modal_theme.cpp
    theme/project/new_canvas_modal_theme.cpp
    theme/project/layer_panel_theme.cpp
    theme/project/layer_panel_clean_theme.cpp
    theme/project/tool_panel_theme.cpp
    theme/project/workspace_widgets_theme.cpp
)

# interface/: a janela montada por zonas (F67 no .agentes/ROADMAP_DETALHES.md). Desligada de fábrica.
target_sources(draw_ui PRIVATE
    interface/interface_spec.cpp
    interface/interface_file.cpp
    interface/interface_upgrade.cpp
    interface/interface_choice.cpp
    interface/interface_colors.cpp
    interface/theme_shades.cpp
    interface/interface_thumbnail.cpp
    interface/piece_icons.cpp
    interface/piece_bank_own.cpp
    interface/small_pieces.cpp
    interface/stabilizer_piece.cpp
    interface/stroke_aids.cpp
    interface/theme_switch.cpp
    interface/tool_grid.cpp
    interface/color_chip.cpp
    interface/favorite_tools.cpp
    interface/tool_options.cpp
    interface/brush_adjust.cpp
    interface/brush_chip.cpp
    interface/brush_picker.cpp
    interface/brush_strip.cpp
    interface/piece_bank.cpp
    interface/piece_bank_return.cpp
    interface/interface_arrange.cpp
    interface/drag_strip.cpp
    interface/panel_box.cpp
    interface/panel_stack.cpp
    interface/float_frame.cpp
    interface/zone_frame.cpp
    interface/zone_frame_fit.cpp
    interface/zone_frame_pin.cpp
    interface/drop_map.cpp
    interface/tab_drop.cpp
    interface/panel_mover.cpp
    interface/live_shell.cpp
    interface/live_shell_install.cpp
    interface/live_shell_reveal.cpp
    interface/live_shell_arrange.cpp
    interface/live_shell_pin.cpp
    interface/interface_startup.cpp
    interface/layout_picker.cpp
)

# document/
target_sources(draw_ui PRIVATE
    document/autosave_manager.cpp
    document/autosave_slot.cpp
    document/doc_tab_bar.cpp
    document/history_panel_widget.cpp
    document/document_controller.cpp
    document/save_format_warnings.cpp
    document/open_warnings.cpp
    document/document_resize.cpp
    document/document_export.cpp
)

# gpu/: preferências efetivas e estado observável dos backends.
target_sources(draw_ui PRIVATE
    gpu/gpu_status.cpp
    gpu/gpu_status.hpp
)

# color/
target_sources(draw_ui PRIVATE
    color/scratchpad.cpp
    color/color_wheel_widget.cpp
    color/color_wheel_geometry.cpp
    color/color_wheel_paint.cpp
    color/color_wheel_shapes.cpp
    color/color_loupe.cpp
    color/eyedropper_loupe.cpp
    color/color_bar_slider.cpp
    color/color_lab.cpp
    color/color_sliders_widget.cpp
    color/scratchpad_widget.cpp
    color/color_palette_widget.cpp
    color/recent_color_tracker.cpp
    color/recent_color_strip.cpp
    color/gradient_bar.cpp
    color/gradient_editor.cpp
)

# tool_panels/
target_sources(draw_ui PRIVATE
    tool_panels/tool_palette.cpp
    tool_panels/linework_tool_icons.cpp
    tool_panels/tool_panel_mix.cpp
    tool_panels/tool_panel_stroke_area.cpp
    tool_panels/tool_panel_bucket.cpp
    tool_panels/tool_panel_guide.cpp
    tool_panels/tool_panel_liquify.cpp
    tool_panels/tool_panel_shape.cpp
    tool_panels/tool_panel_visibility.cpp
    tool_panels/stabilizer_phrase.cpp
    tool_panels/tool_panel_clean.cpp
    tool_panels/brush_size_strip.cpp
    tool_panels/tool_panel_sections.cpp
    tool_panels/tool_panel_page.cpp
    tool_panels/tool_panel_parts.cpp
    tool_panels/slider_value_edit.cpp
    tool_panels/tool_panel_size_input.cpp
    tool_panels/tool_panel_state_sync.cpp
    tool_panels/tool_panel_widget.cpp
    tool_panels/tool_panel_linework_mode.cpp
    tool_panels/tool_panel_linework_options.cpp
    tool_panels/tool_panel_selection_memory.cpp
    tool_panels/quick_bar_widget.cpp
    tool_panels/tool_strip_widget.cpp
    tool_panels/tool_strip_favorites.cpp
    tool_panels/tool_strip_order.cpp
)

# brush/
target_sources(draw_ui PRIVATE
    brush/brush_icon_factory.cpp
    brush/brush_cell_widget.cpp
    brush/brush_cell_stroke.cpp
    brush/brush_palette_widget.cpp
    brush/brush_palette_filter.cpp
    brush/brush_palette_grid.cpp
    brush/brush_palette_preview.cpp
    brush/brush_palette_strokes.cpp
    brush/brush_palette_lists.cpp
    brush/brush_sample.cpp
    brush/brush_palette_restore.cpp
    brush/brush_palette_import.cpp
    brush/brush_palette_menu.cpp
    brush/brush_palette_drag.cpp
    brush/brush_export.cpp
    brush/assets_pack_ui.cpp
    brush/brush_palette_names.cpp
    brush/brush_test_pad_widget.cpp
    brush/brush_settings_dialog.cpp
    brush/brush_settings_dialog_extras.cpp
    brush/brush_editor_dialog.cpp
    brush/brush_editor_icon.cpp
    brush/brush_icon_dialog.cpp
    brush/brush_icon_pad.cpp
    brush/brush_shortcuts.cpp
    brush/brush_param_form.cpp
    brush/brush_preview_canvas.cpp
    brush/brush_stroke_thumbnail.cpp
    brush/brush_mask_editor.cpp
    brush/brush_mask_panel.cpp
    brush/brush_selection_source.cpp
    brush/brush_texture_recipe_form.cpp
    brush/texture_library_dialog.cpp
    brush/brush_tip_recipe_form.cpp
    brush/brush_curve_editor.cpp
    brush/brush_sensors_form.cpp
    brush/brush_texture_qt.cpp
    brush/abr_brush_import.cpp
    brush/brush_import.cpp
    brush/kpp_brush_import.cpp
    brush/kpp_dynamics.cpp
    brush/bundle_brush_import.cpp
    brush/brush_preset_icon.cpp
)

# workspace/
target_sources(draw_ui PRIVATE
    workspace/window_layout_builder.cpp
    workspace/window_layout_persistence.cpp
    workspace/workspace_layout_store.cpp
    workspace/user_settings_store.cpp
    workspace/user_settings_store_colors.cpp
    workspace/workspace_profile_store.cpp
    workspace/workspace_profiles_ui.cpp
)

# canvas/
target_sources(draw_ui PRIVATE
    canvas/floating_canvas_host.cpp
    canvas/floating_canvas_controller.cpp
    canvas/canvas_snapshot_view.cpp
    canvas/canvas_widget.cpp
    canvas/canvas_widget_commands.cpp
    canvas/canvas_widget_view.cpp
    canvas/canvas_widget_coop.cpp
    canvas/canvas_stroke_area_notice.cpp
    canvas/canvas_stroke_handler.cpp
    canvas/canvas_stroke_landing.cpp
    canvas/canvas_stroke_present.cpp
    canvas/canvas_stroke_extend.cpp
    canvas/canvas_stroke_queue.cpp
    canvas/canvas_stroke_worker.cpp
    canvas/canvas_stroke_worker_job.cpp
    canvas/canvas_stroke_worker_publish.cpp
    canvas/canvas_cursor_region.cpp
    canvas/canvas_overlay_renderer.cpp
    canvas/canvas_content_painter.cpp
    canvas/canvas_right_angle_view.cpp
    canvas/canvas_viewport_cache.cpp
    canvas/canvas_gpu_view.cpp
    canvas/canvas_gpu_state.cpp
    canvas/canvas_gpu_resources.cpp
    canvas/canvas_gpu_surface.cpp
    canvas/canvas_surface_painter.cpp
    canvas/canvas_gpu_surface.hpp
    canvas/gpu_tile_textures.cpp
    canvas/tile_reduction.cpp
    gpu/gpu_context.cpp
    gpu/gpu_devices.cpp
    gpu/gpu_layer_session.cpp
    gpu/gpu_tile_landing.cpp
    gpu/gpu_tile_readback.cpp
    gpu/gpu_work_queue.cpp
    gpu/gpu_selection_mask.cpp
    gpu/gpu_stack_tiles.cpp
    gpu/gpu_stroke_view.cpp
    gpu/gpu_stroke_view_paint.cpp
    gpu/gpu_surface_setup.cpp
    gpu/gpu_composed_tile.cpp
    gpu/gpu_context.hpp
    gpu/gpu_dab_accelerator.cpp
    gpu/gpu_dab_state.cpp
    gpu/gpu_dab_idle.cpp
    gpu/gpu_dab_paint.cpp
    gpu/gpu_dab_stamp.cpp
    gpu/gpu_dab_tip_mix.cpp
    canvas/canvas_pen_button.cpp
    canvas/canvas_perf_monitor.cpp
    canvas/canvas_render_handler.cpp
    canvas/canvas_render_dirty.cpp
    canvas/canvas_linework_handler.cpp
    canvas/canvas_linework_overlay.cpp
    canvas/canvas_linework_ops.cpp
    canvas/canvas_linework_curve.cpp
    canvas/canvas_linework_pieces.cpp
    canvas/canvas_key_handler.cpp
    canvas/canvas_pointer_handler.cpp
    canvas/canvas_input_filter.cpp
    canvas/canvas_tool_dispatcher.cpp
    canvas/canvas_bucket_handler.cpp
    canvas/canvas_auto_shape_handler.cpp
    canvas/canvas_auto_shape_redraw.cpp
    canvas/canvas_brush_drag_handler.cpp
    canvas/canvas_eyedropper_handler.cpp
    canvas/canvas_guide_handler.cpp
    canvas/canvas_sheet_guide_handler.cpp
    canvas/canvas_sheet_snap.cpp
    canvas/canvas_rulers.cpp
    canvas/canvas_readout.cpp
    canvas/canvas_mask_overlay.cpp
    canvas/canvas_memory_guard.cpp
    canvas/canvas_liquify_handler.cpp
    canvas/canvas_liquify_momentum.cpp
    canvas/canvas_shape_handler.cpp
    canvas/canvas_symmetry_handler.cpp
    canvas/canvas_symmetry_lines.cpp
    canvas/canvas_navigation_handler.cpp
    canvas/selection_cursor.cpp
    canvas/canvas_selection_handler.cpp
    canvas/canvas_selection_targets.cpp
    canvas/canvas_selection_preview.cpp
    canvas/canvas_selection_morph.cpp
    canvas/canvas_selection_history.cpp
    canvas/canvas_resize_handler.cpp
    canvas/canvas_drop_handler.cpp
    canvas/navigator_widget.cpp
    canvas/selection_launcher_widget.cpp
    canvas/canvas_busy_overlay.cpp
    canvas/canvas_display_filter.cpp
)

# preferences/
target_sources(draw_ui PRIVATE
    preferences/preferences_dialog.cpp
    preferences/preferences_dialog_commit.cpp
    preferences/shortcuts_preferences_page.cpp
    preferences/gpu_preferences_page.cpp
    preferences/interface_preferences_page.cpp
    preferences/input_preferences_page.cpp
    preferences/pressure_preferences_page.cpp
    preferences/pressure_test_pad.cpp
    preferences/theme_preview_session.cpp
    preferences/theme_editor_page.cpp
    preferences/theme_editor_support.cpp
)

# layers/
target_sources(draw_ui PRIVATE
    layers/layer_property_bar.cpp
    layers/layer_property_bar_clean.cpp
    layers/layer_row_builder.cpp
    layers/layer_row_buttons.cpp
    layers/layer_row_menu.cpp
    layers/layer_thumbnail_service.cpp
    layers/layer_action_handler.cpp
    layers/layer_reorder_handler.cpp
    layers/layer_drop_target.cpp
    layers/layer_batch_actions.cpp
    layers/layer_mask_actions.cpp
    layers/layer_mask_chip.cpp
    layers/layer_selection_state.cpp
    layers/layer_clipboard.cpp
    layers/layer_panel_widget.cpp
    layers/layer_panel_commands.cpp
    layers/layer_panel_history.cpp
    layers/layer_panel_toolbar.cpp
    layers/layer_panel_coop.cpp
)

# shortcuts/
target_sources(draw_ui PRIVATE
    shortcuts/keymap_manager.cpp
    shortcuts/shortcut_actions.cpp
    shortcuts/shortcut_registry.cpp
)

# dialogs/
target_sources(draw_ui PRIVATE
    dialogs/new_canvas_dialog.cpp
    dialogs/margin_models.cpp
    dialogs/sheet_margins_dialog.cpp
    dialogs/canvas_resize_preview.cpp
    dialogs/sheet_preview.cpp
    dialogs/selection_morph_dialog.cpp
    dialogs/export_dialog.cpp
    dialogs/export_dialog_run.cpp
    dialogs/export_dialog_document.cpp
    dialogs/export_preview.cpp
    dialogs/about_dialog.cpp
    dialogs/update_checker.cpp
    dialogs/update_checker.hpp
    dialogs/log_viewer_dialog.cpp
    dialogs/brightness_contrast_dialog.cpp
    dialogs/hue_saturation_dialog.cpp
    dialogs/gaussian_blur_dialog.cpp
    dialogs/reference_board.hpp
    dialogs/reference_board.cpp
    dialogs/reference_board_store.hpp
    dialogs/reference_board_store.cpp
    dialogs/reference_shelf.hpp
    dialogs/reference_shelf.cpp
    dialogs/reference_undo.hpp
    dialogs/reference_arrange.hpp
    dialogs/reference_arrange.cpp
    dialogs/reference_grips.hpp
    dialogs/reference_grips.cpp
    dialogs/reference_dock.hpp
    dialogs/reference_dock.cpp
    dialogs/reference_item.hpp
    dialogs/reference_item.cpp
    dialogs/reference_item_io.cpp
    dialogs/reference_item_bar.hpp
    dialogs/reference_item_bar.cpp
    dialogs/reference_note_editor.hpp
    dialogs/reference_window_edit.cpp
    dialogs/reference_window.h
    dialogs/reference_window.cpp
    dialogs/reference_window_boards.cpp
    dialogs/reference_window_chrome.cpp
    dialogs/reference_library_dialog.cpp
    dialogs/reference_window_view.cpp
    dialogs/reference_window_input.cpp
    dialogs/reference_window_paint.cpp
    dialogs/reference_window_desk.cpp
    references/desk_pointer.hpp
    references/desk_pointer.cpp
    references/reference_card.hpp
    references/reference_card.cpp
    references/reference_link_handle.hpp
    references/reference_desk.hpp
    references/reference_desk.cpp
    references/reference_desk_input.cpp
    references/reference_desk_actions.cpp
    references/reference_desk_marks.cpp
    references/reference_detail.hpp
    references/reference_detail.cpp
    dialogs/reference_window_io.hpp
)

# common/
target_sources(draw_ui PRIVATE
    common/app_appearance.cpp
    common/app_appearance.hpp
    common/app_language.cpp
    common/border_rect.hpp
    common/radial_menu.cpp
    common/radial_menu.hpp
    common/segmented_tabs.cpp
    common/menu_finish.cpp
    common/stroke_icon.cpp
    common/ui_icons.cpp
    common/session_marker.cpp
    common/session_marker.hpp
    common/shutdown_hold.cpp
    common/windows_ink_feedback.cpp
    common/window_system_flush.cpp
    common/wintab_support.cpp
    common/ui_icons_glyphs.cpp
    common/ui_icons_layer_buttons.cpp
    common/ui_icons_linework.cpp
)

# qt_bridge/
target_sources(draw_ui PRIVATE
    qt_bridge/qt_logger_bridge.cpp
    qt_bridge/brush_tip_qt_adapter.cpp
    qt_bridge/qt_raster_codec.cpp
)

# coop/
target_sources(draw_ui PRIVATE
    coop/coop_cursor_overlay.cpp
    coop/coop_stroke_overlay.cpp
    coop/coop_dialogs.cpp
    coop/coop_rooms_dialog.cpp
    coop/coop_room_row.cpp
    coop/coop_server_dialog.cpp
    coop/coop_server_list.cpp
    coop/coop_option_frame.cpp
    coop/coop_invite_dialog.cpp
    coop/coop_room_panel.cpp
    coop/coop_controller.cpp
    coop/coop_controller_rooms.cpp
    coop/coop_controller_edit.cpp
    coop/coop_controller_history.cpp
    coop/coop_controller_layer_hooks.cpp
    coop/coop_controller_mask.cpp
    coop/coop_controller_resume.cpp
    coop/coop_controller_identity.cpp
    coop/coop_controller_linework.cpp
    coop/coop_controller_paste.cpp
    coop/coop_controller_panel.cpp
)

# creator/: o Criador de interface (DRAW --criador), aberto por Preferências → Interface.
target_sources(draw_ui PRIVATE
    creator/creator_color_page.cpp
    creator/creator_controls.cpp
    creator/creator_inspector.cpp
    creator/creator_link.cpp
    creator/creator_look.cpp
    creator/creator_model.cpp
    creator/creator_program.cpp
    creator/creator_stage.cpp
    creator/creator_structure_page.cpp
    creator/creator_tabs.cpp
    creator/creator_window.cpp
    creator/creator_window_files.cpp
    creator/edit_overlay.cpp
    creator/piece_list.cpp
)

# welcome/: a tela da primeira abertura.
target_sources(draw_ui PRIVATE
    welcome/floating_picture.cpp
    welcome/choice_cards.cpp
    welcome/welcome_dialog.cpp
    welcome/first_opening.cpp
)

# forms/: Formulários do Qt Designer (AUTOUIC procura em ui/forms).
target_sources(draw_ui PRIVATE
    forms/startmain.ui
    forms/brush_editor_dialog.ui
    forms/brush_icon_dialog.ui
    forms/brush_mask_panel.ui
    forms/brush_texture_recipe.ui
    forms/brush_tip_recipe.ui
    forms/brush_sensors_form.ui
    forms/preferences_dialog.ui
    forms/interface_preferences_page.ui
    forms/creator_behaviour_page.ui
    forms/creator_color_page.ui
    forms/creator_measures_page.ui
    forms/creator_pieces_page.ui
    forms/creator_structure_page.ui
    forms/creator_value_row.ui
    forms/creator_window.ui
    forms/creator_zone_row.ui
    forms/about_dialog.ui
    forms/welcome_dialog.ui
    forms/brightness_contrast_dialog.ui
    forms/hue_saturation_dialog.ui
    forms/gaussian_blur_dialog.ui
    forms/new_canvas_dialog.ui
    forms/sheet_margins_dialog.ui
    forms/log_viewer_dialog.ui
    forms/coop_rooms_dialog.ui
    forms/coop_server_dialog.ui
    forms/coop_invite_dialog.ui
    forms/coop_room_row.ui
    forms/coop_server_row.ui
    forms/coop_address_row.ui
    forms/coop_room_panel.ui
    forms/reference_window.ui
)
