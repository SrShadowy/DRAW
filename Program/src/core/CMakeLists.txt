# Núcleo do motor: ladrilhos, canvas, seleção, Linework, histórico e transação.
# Motor (draw_engine): C++ puro, sem nenhum <Q*> (gate G3).

target_sources(draw_engine PRIVATE
    tile.cpp
    sparse_grid.cpp
    canvas_grid_ops.cpp
    canvas_snapshot.cpp
    canvas.cpp
    canvas_resize.cpp
    selection.cpp
    selection_history.cpp
    selection_combine.cpp
    selection_outline.cpp
    selection_morph.cpp
    selection_stroke.cpp
    linework_model.cpp
    linework_spline.cpp
    linework_rasterizer.cpp
    linework_history.cpp
    linework_editing.cpp
    history_operations.cpp
    history_manager.cpp
    document_transaction.cpp
    document_transaction_mask.cpp
    layer_mask.cpp
    layer_tree.cpp
    wet_paint_dry.cpp
    logger.cpp
)
