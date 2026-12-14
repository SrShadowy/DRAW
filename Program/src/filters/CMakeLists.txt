# Filtros de imagem (contas puras).
# Motor (draw_engine): C++ puro, sem nenhum <Q*> (gate G3).

target_sources(draw_engine PRIVATE
    filter_math.cpp
    filter_runner.cpp
)
