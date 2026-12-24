#include "brush_default_presets.hpp"
#include "brush_builtin_tips.hpp"
#include "brush_pattern_generators.hpp"
#include "../core/base/ui_text_mark.hpp"

namespace Draw {

namespace {

constexpr double kPercentOf = 100;
constexpr double kSmoothPathSpacing = 4 / kPercentOf;   // fita: um vértice a cada 4% do diâmetro
constexpr double kChainLinkSpacing = 72 / kPercentOf;   // corrente: elos sobrepostos

} // namespace

void AppendDefaultBrushPresets(std::vector<BrushPreset>& out_presets) {
    // 1. Caneta Tinta
    BrushPreset pen;
    pen.id = "builtin_pen";
    pen.name = DRAW_UI_TEXT("Draw::UiText", "Caneta Tinta");
    pen.category = "Caneta";
    pen.tool_category = ToolCategory::Pen;
    pen.is_builtin = true;
    pen.params.mode = BrushPaintMode::Color;
    pen.params.size = 10.0;
    pen.params.spacing = 0.04;
    pen.params.hardness = 0.95;
    pen.params.density = 1.0;
    pen.params.min_density_ratio = 1.0;
    out_presets.push_back(pen);

    // 2. Aerógrafo
    BrushPreset air;
    air.id = "builtin_airbrush";
    air.name = DRAW_UI_TEXT("Draw::UiText", "Aerógrafo");
    air.category = "Caneta";
    air.tool_category = ToolCategory::Airbrush;
    air.is_builtin = true;
    air.params.mode = BrushPaintMode::Color;
    air.params.size = 50.0;
    air.params.spacing = 0.05;
    air.params.hardness = 0.0;
    air.params.density = 0.35;
    out_presets.push_back(air);

    // 3. Pincel de Óleo
    BrushPreset oil;
    oil.id = "builtin_oil";
    oil.name = DRAW_UI_TEXT("Draw::UiText", "Pincel Óleo");
    oil.category = "Pintura";
    oil.is_builtin = true;
    oil.params.mode = BrushPaintMode::Brush;
    oil.params.size = 24.0;
    oil.params.spacing = 0.07;
    oil.params.hardness = 0.75;
    oil.params.color_blending = 0.65;
    oil.params.dilution = 0.15;
    oil.params.persistence = 0.70;
    out_presets.push_back(oil);

    // 4. Pincel Chato (Caligrafia/Fita)
    BrushPreset flat;
    flat.id = "builtin_flat";
    flat.name = DRAW_UI_TEXT("Draw::UiText", "Pincel Chato");
    flat.category = "Pintura";
    flat.is_builtin = true;
    flat.params.mode = BrushPaintMode::Color;
    flat.params.size = 28.0;
    flat.params.spacing = 0.04;
    flat.params.hardness = 0.90;
    flat.params.roundness = 0.30;
    flat.params.follow_direction = true;
    out_presets.push_back(flat);

    // 5. Aquarela Suave
    BrushPreset water;
    water.id = "builtin_water";
    water.name = DRAW_UI_TEXT("Draw::UiText", "Aquarela Suave");
    water.category = "Pintura";
    water.is_builtin = true;
    water.params.mode = BrushPaintMode::WaterColor;
    water.params.size = 35.0;
    water.params.spacing = 0.08;
    water.params.hardness = 0.40;
    water.params.color_blending = 0.75;
    water.params.dilution = 0.50;
    out_presets.push_back(water);

    // 6. Marcador
    BrushPreset marker;
    marker.id = "builtin_marker";
    marker.name = DRAW_UI_TEXT("Draw::UiText", "Marcador");
    marker.category = "Pintura";
    marker.tool_category = ToolCategory::Pencil;
    marker.is_builtin = true;
    marker.params.mode = BrushPaintMode::Marker;
    marker.params.size = 18.0;
    marker.params.spacing = 0.05;
    marker.params.hardness = 0.95;
    marker.params.density = 0.50;
    out_presets.push_back(marker);

    // 6b. Lápis Sketch — versão DRAW do "Pencil 1 Sketch (mypaint)" do Krita: grafite leve e
    // granulado sobre papel. O traço é pequeno e de dureza alta; a pressão manda na opacidade (com
    // um degrau até ~35%, como o preset original) e no espalhamento (leve = mais solto). O grão sai
    // do papel procedural no modo Subtrair e da variação de tamanho/opacidade por carimbo.
    BrushPreset pencil;
    pencil.id = "builtin_pencil_sketch";
    pencil.name = DRAW_UI_TEXT("Draw::UiText", "Lápis Sketch");
    pencil.category = "Lápis";
    pencil.tool_category = ToolCategory::Pencil;
    pencil.is_builtin = true;
    pencil.tags = {DRAW_UI_TEXT("Draw::UiText", "grafite"), DRAW_UI_TEXT("Draw::UiText", "esboço"), DRAW_UI_TEXT("Draw::UiText", "textura"), DRAW_UI_TEXT("Draw::UiText", "pressão")};
    pencil.texture_path = kPaperTexturePath;
    pencil.texture_recipe.source = TextureSource::Paper;
    pencil.texture_recipe.size = kPaperTextureSide;
    pencil.texture_recipe.detail = kPaperTextureDetail;
    pencil.texture_recipe.seed = kPaperTextureSeed;
    pencil.params.mode = BrushPaintMode::Color;
    pencil.params.size = 5.0;
    pencil.params.min_size_ratio = 1.0;      // o lápis mantém a largura; a pressão mexe na opacidade
    pencil.params.density = 0.70;
    pencil.params.min_density_ratio = 1.0;   // o degrau de pressão fica no sensor de opacidade
    pencil.params.hardness = 0.80;
    pencil.params.spacing = 0.14;            // ~3,57 carimbos por raio, o do MyPaint
    pencil.params.color_blending = 0.08;     // leve esfumado de grafite
    pencil.params.size_jitter = 0.20;
    pencil.params.opacity_jitter = 0.20;
    pencil.params.scatter = 0.35;
    pencil.params.color_value_jitter = 0.08;
    pencil.params.texture = BuiltinBrushTip(kPaperTexturePath);
    pencil.params.texture_mode = BrushTextureMode::Subtract;
    pencil.params.texture_strength = 0.95;
    pencil.params.texture_min_strength_ratio = 0.35;
    pencil.params.sensors = {
        SensorLink{SensorTarget::Opacity, SensorInput::Pressure, {{0.0, 0.0}, {0.35, 0.0}, {1.0, 1.0}}},
        SensorLink{SensorTarget::Scatter, SensorInput::Pressure, {{0.0, 1.0}, {0.4, 0.7}, {1.0, 0.2}}},
    };
    out_presets.push_back(pencil);

    // 7. Borrão
    BrushPreset smudge;
    smudge.id = "builtin_smudge";
    smudge.name = DRAW_UI_TEXT("Draw::UiText", "Borrão / Smudge");
    smudge.category = "Pintura";
    smudge.tool_category = ToolCategory::Blend;
    smudge.is_builtin = true;
    smudge.params.mode = BrushPaintMode::Smudge;
    smudge.params.size = 26.0;
    smudge.params.spacing = 0.08;
    smudge.params.persistence = 0.50;
    out_presets.push_back(smudge);

    // 8. Desfoque
    BrushPreset blur;
    blur.id = "builtin_blur";
    blur.name = DRAW_UI_TEXT("Draw::UiText", "Desfoque");
    blur.category = "Pintura";
    blur.tool_category = ToolCategory::Blend;
    blur.is_builtin = true;
    blur.params.mode = BrushPaintMode::Blur;
    blur.params.size = 32.0;
    blur.params.spacing = 0.08;
    blur.params.hardness = 0.50;
    out_presets.push_back(blur);

    // 9. Borracha Macia
    BrushPreset eraser;
    eraser.id = "builtin_eraser";
    eraser.name = DRAW_UI_TEXT("Draw::UiText", "Borracha");
    eraser.category = "Caneta";
    eraser.tool_category = ToolCategory::Eraser;
    eraser.is_builtin = true;
    eraser.params.mode = BrushPaintMode::Eraser;
    eraser.params.size = 25.0;
    eraser.params.spacing = 0.08;
    eraser.params.hardness = 0.80;
    out_presets.push_back(eraser);

    // 11. Óleo semi-realista: dedo com tinta própria, mistura de pigmento, cerdas e tela.
    BrushPreset real;
    real.id = "builtin_oil_pigment";
    real.name = DRAW_UI_TEXT("Draw::UiText", "Óleo Real");
    real.category = "Pintura";
    real.is_builtin = true;
    real.tip_image_path = kBristleTipPath;
    real.texture_path = kCanvasTexturePath;
    real.params.mode = BrushPaintMode::Smudge;
    real.params.mix_mode = ColorMixMode::Pigment;
    real.params.smudge_paint = 0.16;
    real.params.persistence = 0.80;
    real.params.size = 48.0;
    real.params.min_size_ratio = 0.6;
    real.params.spacing = 0.05;
    real.params.density = 0.95;
    real.params.min_density_ratio = 0.45;
    real.params.follow_direction = true;
    real.params.custom_tip = BuiltinBrushTip(kBristleTipPath);
    real.params.texture = BuiltinBrushTip(kCanvasTexturePath);
    real.params.texture_mode = BrushTextureMode::Subtract;
    real.params.texture_strength = 1.0;
    real.params.texture_min_strength_ratio = 0.7;

    // Fita (editor, bloco 7): renda gerada por código dobrada ao longo do traço. Espaçamento baixo =
    // caminho liso (cada passo do traço é um segmento da fita).
    BrushPreset lace;
    lace.id = "builtin_lace_ribbon";
    lace.name = DRAW_UI_TEXT("Draw::UiText", "Renda (Fita)");
    lace.category = "Decoração";
    lace.is_builtin = true;
    lace.params.mode = BrushPaintMode::Color;
    lace.params.size = 40;
    lace.params.spacing = kSmoothPathSpacing;
    lace.params.ribbon = true;
    lace.params.custom_tip = MakeLaceStrip();
    out_presets.push_back(lace);

    // Corrente (editor, bloco 1): elo de frente e elo de lado em sequência, seguindo o traço; o
    // espaçamento menor que o elo faz a barra de um elo passar por dentro do anel do outro.
    BrushPreset chain;
    chain.id = "builtin_chain";
    chain.name = DRAW_UI_TEXT("Draw::UiText", "Corrente");
    chain.category = "Decoração";
    chain.is_builtin = true;
    chain.params.mode = BrushPaintMode::Color;
    chain.params.size = 36;
    chain.params.hardness = 1;
    chain.params.spacing = kChainLinkSpacing;
    chain.params.follow_direction = true;
    chain.params.tip_frames = MakeChainLinks();
    chain.params.custom_tip = chain.params.tip_frames.front();
    chain.params.tip_frame_order = TipFrameOrder::Sequence;
    out_presets.push_back(chain);

    // 10. Borrão de Óleo: as mesmas cerdas, tela e mistura de pigmento do Óleo Real, sem tinta
    // própria. Só arrasta e mistura o que já está na tela; retém mais tinta na ponta para a cor ir
    // mais longe e mistura as cores dentro da largura da ponta (passadas ao longo da divisa entre
    // duas cores deixam faixas graduadas, como tinta de verdade). Fica antes do Óleo Real, que
    // continua sendo o último preset padrão.
    BrushPreset oil_smudge = real;
    oil_smudge.id = "builtin_oil_smudge";
    oil_smudge.name = DRAW_UI_TEXT("Draw::UiText", "Borrão de Óleo");
    oil_smudge.tool_category = ToolCategory::Blend;
    oil_smudge.params.smudge_paint = 0;
    oil_smudge.params.persistence = 0.90;
    oil_smudge.params.smudge_tip_mix = 0.5;
    out_presets.push_back(oil_smudge);

    // 11. F21f — Pincel de Tinta: a ponta carrega várias cores (patch, como o dedo), pega tinta do
    // canvas, gasta a carga e recarrega com a cor ativa. Mistura de pigmento para azul + amarelo
    // virar verde. Fica antes do Óleo Real, que continua sendo o último preset padrão.
    BrushPreset ink;
    ink.id = "builtin_ink_brush";
    ink.name = DRAW_UI_TEXT("Draw::UiText", "Pincel de Tinta");
    ink.category = "Pintura";
    ink.is_builtin = true;
    ink.params.mode = BrushPaintMode::Color;
    ink.params.size = 30.0;
    ink.params.min_size_ratio = 0.4;
    ink.params.spacing = 0.06;
    ink.params.hardness = 0.70;
    ink.params.density = 1.0;
    ink.params.persistence = 0.65;
    ink.params.carry_ink = true;
    ink.params.ink_charge = 0.35;
    ink.params.mix_mode = ColorMixMode::Pigment;
    out_presets.push_back(ink);

    // 12. F21g — Cerdas: a ponta vira um leque de sub-carimbos; cada cerda carrega a própria cor
    // (amostrada da tela) e a própria carga, que gasta e recarrega ao longo do traço. Fica antes do
    // Óleo Real, que continua sendo o último preset padrão.
    BrushPreset bristles;
    bristles.id = "builtin_bristle_brush";
    bristles.name = DRAW_UI_TEXT("Draw::UiText", "Cerdas");
    bristles.category = "Pintura";
    bristles.is_builtin = true;
    bristles.params.mode = BrushPaintMode::Color;
    bristles.params.size = 46.0;
    bristles.params.min_size_ratio = 0.35;
    bristles.params.density = 0.95;
    bristles.params.min_density_ratio = 0.5;
    bristles.params.hardness = 0.75;
    bristles.params.spacing = 0.05;
    bristles.params.persistence = 0.65;
    bristles.params.carry_ink = true;
    bristles.params.ink_charge = 0.30;
    bristles.params.mix_mode = ColorMixMode::Pigment;
    bristles.params.bristle_count = 12;
    bristles.params.bristle_spread = 0.9;
    bristles.params.bristle_width = 0.22;
    bristles.params.bristle_tilt = 0.6;
    out_presets.push_back(bristles);

    // 13. Óleo Real (definido acima; continua o último preset padrão).
    out_presets.push_back(real);
}

} // namespace Draw
