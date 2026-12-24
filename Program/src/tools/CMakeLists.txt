# Ferramentas: balde, gradiente, recorte, seleção, transformar, mover, formas, régua e simetria.

target_sources(draw_ui PRIVATE
    bucket_tool.cpp
    bucket_detect.cpp
    bucket_fill_mask.cpp
    bucket_source.cpp
    bucket_fill_writer.cpp
    polygon_coverage.cpp
    gradient_tool.cpp
    crop_tool.cpp
    selection_tool.cpp
    transform_capture.cpp
    transform_geometry.cpp
    transform_overlay.cpp
    transform_tool.cpp
    transform_tool_group.cpp
    move_tool.cpp
    move_tool_step.cpp
    shape_tool.cpp
    stroke_guide.cpp
    stroke_symmetry.cpp
)
