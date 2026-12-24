# Compositor: mesclagem por linha, cache de ladrilhos e renderização.
# Motor (draw_engine): C++ puro, sem nenhum <Q*> (gate G3).

target_sources(draw_engine PRIVATE
    tile_pixel_convert.cpp
    renderer.cpp
    layer_merge.cpp
    group_outline.cpp
    renderer_outline.cpp
    renderer_groups.cpp
    renderer_clip.cpp
    renderer_partial.cpp
    layer_sandwich.cpp
    renderer_tile.cpp
    blend_row_normal.cpp
    blend_row_source.cpp
    blend_row_separable.cpp
    blend_row_contrast.cpp
    blend_row_recolor.cpp
    tile_compositor_pool.cpp
    tile_projection_cache.cpp
    bench_runner.cpp
    bench_sweep.cpp
)
