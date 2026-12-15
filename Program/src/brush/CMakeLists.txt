# Pincel: motor do traço, carimbadores, sensores, mistura e presets.
# Motor (draw_engine): C++ puro, sem nenhum <Q*> (gate G3).

target_sources(draw_engine PRIVATE
    stabilizer.cpp
    interpolator.cpp
    brush_tip.cpp
    brush_default_presets.cpp
    brush_param_catalog.cpp
    stroke_auto_shape.cpp
    stroke_auto_shape_polygon.cpp
    brush_preset_json.cpp
    brush_recipe_json.cpp
    mini_json.cpp
    brush_dab_variation.cpp
    brush_engine_sketch.cpp
    brush_engine_ribbon.cpp
    brush_engine_color.cpp
    brush_pattern_generators.cpp
    brush_texture_generators.cpp
    brush_tip_generators.cpp
    color_jitter.cpp
    brush_sensors.cpp
    pressure_curve.cpp
    brush_engine_sensors.cpp
    brush_manager.cpp
    brush_ink_dynamics.cpp
    brush_engine.cpp
    brush_engine_bristles.cpp
    brush_engine_smudge.cpp
    brush_engine_border.cpp
    brush_tile_stamper.cpp
    brush_tile_stamper_interior.cpp
    brush_tile_stamper_color_blend.cpp
    brush_tile_stamper_ordered.cpp
    smudge_mix_stamp.cpp
    brush_wet_paint.cpp
    brush_tile_stamper_modes.cpp
    brush_tile_stamper_mask.cpp
    brush_tile_stamper_fx.cpp
    brush_tile_stamper_mix.cpp
    smudge_source.cpp
    smudge_mix.cpp
    smudge_tip_mix.cpp
    color_mix.cpp
    brush_builtin_tips.cpp
    stroke_session.cpp
)
