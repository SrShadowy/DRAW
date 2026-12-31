# Núcleo do motor: ladrilhos, canvas, seleção, Linework, histórico e transação.
# Motor (draw_engine): C++ puro, sem nenhum <Q*> (gate G3).

target_sources(draw_engine PRIVATE
    tiles/tile.cpp
    tiles/sparse_grid.cpp
    canvas/canvas_grid_ops.cpp
    canvas/canvas_snapshot.cpp
    canvas/canvas.cpp
    canvas/canvas_resize.cpp
    canvas/canvas_reorient.cpp
    selection/selection.cpp
    selection/selection_history.cpp
    selection/selection_combine.cpp
    selection/selection_outline.cpp
    selection/selection_morph.cpp
    selection/selection_stroke.cpp
    linework/linework_model.cpp
    linework/linework_spline.cpp
    linework/linework_rasterizer.cpp
    linework/linework_history.cpp
    linework/linework_editing.cpp
    linework/linework_cut.cpp
    linework/linework_handles.cpp
    linework/linework_mapping.cpp
    history/history_operations.cpp
    history/history_manager.cpp
    history/history_layer_records.cpp
    history/history_open_step.cpp
    history/document_transaction.cpp
    history/document_transaction_mask.cpp
    history/document_transaction_tile_snapshots.cpp
    history/document_transaction_hook.cpp
    layers/layer_mask.cpp
    layers/layer_tree.cpp
    layers/layer_arrangement.cpp
    effects/wet_paint_dry.cpp
    effects/gradient_ramp.cpp
    liquify/liquify_field.cpp
    liquify/liquify_brush.cpp
    liquify/liquify_noise.cpp
    liquify/liquify_warp.cpp
    liquify/liquify_session.cpp
    liquify/liquify_session_history.cpp
    liquify/liquify_session_after_gesture.cpp
    base/logger.cpp
    base/thread_scratch.cpp
    base/crash_log.cpp
    base/memory_reserve.cpp
)

if (WIN32)
    target_sources(draw_engine PRIVATE
        base/crash_log_windows.cpp
        base/crash_symbols_windows.cpp
    )
endif()
