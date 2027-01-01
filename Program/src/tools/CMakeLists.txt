# Ferramentas: balde, gradiente, recorte, seleção, transformar, mover, formas, régua e simetria.

# Sem Qt, no motor: a detecção de áreas (o pincel também a usa, F65, e com ele a sala e a gravação) e o
# modelo das guias da folha (gravado pelo settings.bin).
target_sources(draw_engine PRIVATE
    bucket_detect.cpp
    bucket_fill_mask.cpp
    bucket_source.cpp
    sheet_guides.cpp
    stroke_area.cpp
)

target_sources(draw_ui PRIVATE
    bucket_tool.cpp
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
    guide_path.cpp
    guide_path_edit.cpp
    stroke_symmetry.cpp
)
