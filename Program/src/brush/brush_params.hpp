#pragma once

#include "../core/base/types.hpp"
#include "../core/effects/border_effect.hpp"
#include "brush_sensors.hpp"
#include "stabilizer.hpp"
#include <string>
#include <memory>
#include <vector>

namespace Draw {

class BrushTip;

// Modos de Pincel do SAI e softwares modernos
enum class BrushPaintMode : uint8_t {
    Color = 0,    // Normal Color (Caneta / Aerógrafo)
    Brush,        // Pincel com Blending / Diluição
    WaterColor,   // Pincel d'Água (alta diluição, mistura úmida contínua)
    Marker,       // Marcador translúcido
    BinaryPen,    // Pincel binário 1-bit sem anti-aliasing
    Eraser,       // Borracha
    Blur,         // Desfoque dos pixels sob a ponta
    Smudge        // Borrão / Dedo
};

// Smudge / Dedo — contrato em agents/15_smudge_finger_spec.md (F13).
// O arraste e proporcional ao raio, nao ao numero de pixels: o efeito muda de magnitude,
// nunca de natureza, quando o pincel cresce.
// Modelo: patch de tinta RGBA pre-multiplicada carregado pela ponta (SmudgeAccumulator).
// `persistence` e a fracao do patch retida por dab; a cada dab o patch "escorrega" (1 − persistence)
// do deslocamento, entao o alcance ~ tamanho / (1 − persistence), independente do spacing.
inline constexpr int32_t kSmudgePatchMarginPx = 3;
// O patch anda junto com a ponta: um passo grande entre dabs desenha uma copia-fantasma das bordas
// arrastadas a cada passo (faixas). O dedo subdivide o passo para nunca exceder isto, em pixels.
inline constexpr double kSmudgeMaxStepPx = 2.0;
// Comprimento de referencia das taxas do dedo = diametro × isto (o spacing do preset "Borrao").
inline constexpr double kSmudgeReferenceStep = 0.08;  // folga do patch alem do diametro do dab

// F21f: recarga padrão da cor ativa por comprimento de referência no pincel que carrega tinta.
inline constexpr double kDefaultInkCharge = 0.5;

// Aquarela: a diluição reduz o alfa depositado (usado pela dinâmica e pelas cerdas, que pulam a
// dinâmica de uma cor só para não misturar duas vezes).
inline constexpr double kWaterColorDilutionAlphaScale = 0.5;

// F21g — cerdas: a ponta vira um conjunto de sub-carimbos pequenos, cada um com cor e carga próprias.
// `bristle_count` = 0 desliga (o traço de antes). O leque abre com a pressão (`spread`) e o conjunto
// desloca na direção da inclinação (`tilt`); `width` é o diâmetro de cada cerda como fração do pincel.
inline constexpr int kMaxBristles = 32;
inline constexpr double kMinBristleWidth = 0.05;
inline constexpr double kMaxBristleWidth = 0.5;
inline constexpr double kDefaultBristleWidth = 0.25;
inline constexpr double kDefaultBristleSpread = 0.9;
inline constexpr double kDefaultBristleTilt = 0.5;

// F21h — tinta molhada entre traços (ADR 002): o carimbo grava umidade no plano da camada, que
// seca em `wet_strokes` traços; ao pegar tinta, o pixel seco pesa `dry_pickup` e o molhado pesa 1.
inline constexpr int kMinWetStrokes = 1;
inline constexpr int kMaxWetStrokes = 64;
inline constexpr int kDefaultWetStrokes = 8;
inline constexpr double kDefaultDryPickup = 1;

// F65 — maior abertura na linha que o traço preso à área trata como fechada, em pixels (0 = nenhuma).
inline constexpr int kMaxAreaGapPx = 32;

// Como o pincel mistura cores (contrato em color_mix.hpp).
enum class ColorMixMode : uint8_t {
    Regular = 0,
    Perceptual,
    Pigment
};

// Modos que misturam cor e aceitam ColorMixMode (borracha, binário e desfoque não).
[[nodiscard]] constexpr bool SupportsColorMix(BrushPaintMode mode) noexcept {
    return mode == BrushPaintMode::Color || mode == BrushPaintMode::Brush ||
           mode == BrushPaintMode::WaterColor || mode == BrushPaintMode::Marker ||
           mode == BrushPaintMode::Smudge;
}

// F19 — como a textura de padrão entra na cobertura da forma (os dois modos do Krita usados nos
// presets reais): multiplicar = forma × textura × força; subtrair = forma − (textura + 1 − força).
enum class BrushTextureMode : uint8_t {
    Multiply = 0,
    Subtract
};
// Fita (editor de pincel, bloco 7): a imagem da ponta é dobrada ao longo do traço em vez de
// carimbada — o comprimento percorrido é o eixo U (a imagem repete) e a largura do pincel é o eixo V.
// `ribbon_scale` multiplica o comprimento de uma repetição (largura × proporção da imagem).
inline constexpr double kMaxRibbonScale = 10;
inline constexpr double kMinRibbonScale = 1 / kMaxRibbonScale;

// Ordem dos quadros da ponta animada (editor de pincel, bloco 1).
enum class TipFrameOrder : uint8_t {
    Random = 0,
    Sequence
};

inline constexpr int kMaxTextureDimension = 512;   // mesmo teto das pontas (coop envia pelo mesmo canal)
inline constexpr int kMaxAirbrushRate = 1000;      // carimbos por segundo
inline constexpr int kDefaultAirbrushRate = 20;    // padrão do Krita

// Teto do espaçamento (fração do diâmetro): o do coop e o da importação (o spray do Krita espaça pela
// área). Vale também para o slider das Configurações e para o estado salvo do pincel.
inline constexpr int kMaxSpacingPercent = 1000;
inline constexpr double kMaxBrushSpacing = kMaxSpacingPercent / 100;

// Tetos da variação de carimbo (F17).
inline constexpr int kMaxDabCount = 16;
inline constexpr int kMaxScatterDiameters = 100;   // spray do Krita: área de até ~100× a partícula
inline constexpr int kMaxRotationJitterDeg = 360;
// Teto da espessura das ligações do modo Sketch (F18), em px.
inline constexpr int kMaxSketchLineWidthPx = 50;

// Parâmetros do Pincel
// Campo novo aqui: o compilador para em dab_capabilities.cpp (CheckBrushParamsInventory) até você
// decidir se o campo vira um DabFeature em StrokeRequirements (e provar em DabCapabilities/GpuDab).
// Ausência de capacidade = processador; não basta acrescentar o nome à lista.
struct BrushParams {
    std::string name = "Pincel";
    BrushPaintMode mode = BrushPaintMode::Color;

    // Tamanho e Sensibilidade de Pressão
    double size = 15.0;             // Diâmetro em pixels
    double min_size_ratio = 0.0;    // Tamanho mínimo, fração do tamanho [0.0, 1.0]

    // Densidade / Opacidade
    double density = 1.0;           // Densidade do carimbo [0.0, 1.0]
    double min_density_ratio = 0.0; // Densidade mínima, fração da densidade [0.0, 1.0]
    double hardness = 0.8;          // Dureza da borda [0.0, 1.0]

    // Dinâmica de Mistura de Cores
    double color_blending = 0.5;    // Taxa de mistura com cor do canvas [0.0, 1.0]
    double dilution = 0.0;          // Diluição em água [0.0, 1.0]
    double persistence = 0.7;       // Persistência da tinta na ponta [0.0, 1.0]

    // Espaçamento e Distribuição de Carimbos (Dabs / Réplicas)
    double spacing = 0.08;          // Fração do diâmetro [0.01, 2.0]

    // Espaço de mistura (modos de SupportsColorMix) e, só no dedo, quanto da cor ativa o pincel
    // repõe na ponta [0, 1].
    ColorMixMode mix_mode = ColorMixMode::Regular;
    double smudge_paint{};
    // Só no dedo: quanto as cores carregadas se misturam DENTRO da largura da ponta, por comprimento
    // de referência [0, 1]. 0 = cada ponto da ponta leva a sua cor (fios lado a lado); 1 = a ponta
    // leva uma cor só, a média do que carrega (amarelo + azul arrastados viram um verde).
    double smudge_tip_mix{};

    // Formato da Ponta Personalizada (Tip Shape / Imagem de Carimbo)
    std::shared_ptr<BrushTip> custom_tip = nullptr;
    double tip_angle_deg = 0.0;     // Rotação da ponta em graus [0, 360]
    bool follow_direction = false;  // Rotaciona dinamicamente seguindo o vetor do traço
    double roundness = 1.0;         // Proporção de aspecto [0.1, 1.0] (achatamento)

    // Textura de Papel e Blotmap
    std::string texture_name = "";  // Textura de tela/papel
    double texture_strength = 0.0;  // Intensidade da textura [0.0, 1.0]
    std::string blotmap_name = "";  // Mapa de ponta/mancha
    
    // Variação de carimbo (F17, contrato em brush_dab_variation.hpp). Tudo no padrão = traço
    // idêntico ao de antes. O sorteio sai de uma semente do 1º ponto do traço: undo, replay e coop
    // desenham os mesmos carimbos (I8).
    double scatter{};                // deslocamento sorteado, em diâmetros [0, kMaxScatterDiameters]
    int dab_count = 1;               // carimbos por passo do traço (spray) [1, kMaxDabCount]
    double size_jitter{};            // [0, 1]: tamanho sorteado em [1 − j, 1] × o da pressão
    double opacity_jitter{};         // [0, 1]: opacidade sorteada em [1 − j, 1] × a da pressão
    double rotation_jitter_deg{};    // [0, 360]: rotação sorteada em ±metade disto
    // Ponta animada (.gih): um quadro por carimbo; custom_tip é o 1º.
    std::vector<std::shared_ptr<BrushTip>> tip_frames;
    // Qual quadro cada carimbo usa: sorteado (padrão, o de antes) ou em sequência (corrente: elo A,
    // elo B, ...; o quadro é a contagem de carimbos do traço módulo o número de quadros).
    TipFrameOrder tip_frame_order = TipFrameOrder::Random;
    // Fita (renda, galão, corrente contínua): ver kMinRibbonScale. Desligada = carimbos (o de antes).
    bool ribbon = false;
    double ribbon_scale = 1;

    // Modo Sketch (F18, contrato em brush_engine_sketch.cpp; motor "sketch" do Krita / Harmony).
    // Ligado, o pincel NÃO carimba a ponta: cada passo liga o ponto atual, com linhas finas, aos
    // pontos anteriores do próprio traço que estão dentro do raio (metade do diâmetro pela pressão).
    bool sketch = false;
    double sketch_line_width = 1;     // espessura das ligações, px [1, kMaxSketchLineWidthPx]
    double sketch_offset{};           // [0, 1]: recuo das pontas, fração da distância entre os pontos
    double sketch_density = 1;        // [0, 1]: probabilidade de cada ligação ser desenhada
    bool sketch_magnetify = true;     // liga até o ponto antigo (falso: segmento simétrico no atual)
    bool sketch_link_previous = true; // também desenha a linha do passo anterior ao atual

    // F19 — textura de padrão: máscara 8 bits (0 = buraco, 255 = cheio) repetida em coordenadas do
    // canvas. Usa texture_strength (acima) como força; nulo = sem textura (traço idêntico ao de antes).
    std::shared_ptr<BrushTip> texture;
    BrushTextureMode texture_mode = BrushTextureMode::Multiply;
    double texture_min_strength_ratio = 1;   // força com pressão zero, fração de texture_strength [0, 1]
    // Editor, bloco 2: deslocamento da textura (px) e textura presa ao carimbo (cada carimbo vê a
    // mesma região da textura, a partir do centro dele) em vez de presa ao canvas (contínua, o padrão).
    int texture_offset_x = 0;
    int texture_offset_y = 0;
    bool texture_per_dab = false;
    // Editor, bloco 4 — variação de cor: matiz ± graus [0, 180], saturação e brilho ± fração [0, 1].
    // Por carimbo (padrão) ou uma vez por traço. Tudo 0 = a cor ativa (o de antes).
    double color_hue_jitter_deg{};
    double color_saturation_jitter{};
    double color_value_jitter{};
    bool color_jitter_per_stroke = false;
    // Editor, bloco 5 (F21e): entradas do traço ligadas a alvos do carimbo por curvas. Vazia = nada
    // muda (o de antes). Fora do catálogo (é uma lista): JSON e coop têm leitura própria.
    std::vector<SensorLink> sensors;
    // F19 — airbrush: também carimba com o TEMPO do evento da caneta (não do relógio: I8/G4),
    // inclusive parada. airbrush_rate carimbos por segundo.
    bool airbrush = false;
    double airbrush_rate = kDefaultAirbrushRate;

    // Nível de Estabilização
    StabilizerLevel stabilizer = StabilizerLevel::L5;

    // F21f — pincel que carrega tinta: a ponta guarda um patch de várias cores (como o dedo), pega
    // tinta do canvas, gasta a carga ao longo do traço e recarrega com a cor ativa. A retenção da
    // carga é `persistence`. Desligado nos modos de pintura = o caminho de antes. Fica no fim da
    // struct para não deslocar as inicializações agregadas posicionais (tool_palette).
    bool carry_ink = false;
    double ink_charge = kDefaultInkCharge;  // recarga da cor ativa por comprimento de referência [0.0, 1.0]

    // F21g — cerdas: sub-carimbos com cor e carga próprias (ver kMaxBristles). 0 = desligado.
    int bristle_count = 0;
    double bristle_spread = kDefaultBristleSpread;  // abertura do leque com a pressão [0.0, 1.0]
    double bristle_width = kDefaultBristleWidth;    // diâmetro de cada cerda, fração do pincel
    double bristle_tilt = kDefaultBristleTilt;      // deslocamento do conjunto pela inclinação [0.0, 1.0]

    // F21h — tinta molhada entre traços (ver kDefaultWetStrokes). Desligado = o traço de antes.
    bool wet_paint = false;
    int wet_strokes = kDefaultWetStrokes;      // traços até secar [kMinWetStrokes, kMaxWetStrokes]
    double dry_pickup = kDefaultDryPickup;     // quanto se pega da tinta seca [0, 1]

    // Contorno do traço (configuração em core/border_effect.hpp). Desligado = traço idêntico ao de
    // antes; a cor é escolhida no pincel e vai no preset e no coop junto com os outros parâmetros.
    BorderEffect border;

    // F65 — o traço fica na área onde começou: as linhas das camadas de referência são a
    // parede (tools/stroke_area.hpp). Sem camada de referência, sai como sempre.
    bool stay_in_area = false;
    int area_gap_px = 0;   // abertura na linha até este tamanho conta como fechada [0, kMaxAreaGapPx]; 0 = nenhuma
};

// A fita vale nos modos que pintam ou apagam com a cor ativa (dedo e desfoque continuam carimbo).
[[nodiscard]] inline bool UsesRibbon(const BrushParams& params) noexcept {
    return params.ribbon && params.mode != BrushPaintMode::Smudge && params.mode != BrushPaintMode::Blur;
}

// F21f: modos de pintura que podem carregar um patch de tinta próprio (o dedo tem o seu).
[[nodiscard]] inline bool SupportsCarryInk(BrushPaintMode mode) noexcept {
    return mode == BrushPaintMode::Color || mode == BrushPaintMode::Brush ||
           mode == BrushPaintMode::WaterColor;
}

// Pintar com a cor transparente apaga. Vale nos modos que pintam com a cor ativa: o traço segue o
// caminho da borracha, com a ponta do próprio pincel. A caneta binária grava a cor ativa pixel a
// pixel e por isso já apaga sozinha (sem borda suave); dedo e desfoque não pintam com a cor ativa.
[[nodiscard]] inline bool ErasesWithTransparentColor(BrushPaintMode mode) noexcept {
    return mode == BrushPaintMode::Color || mode == BrushPaintMode::Brush ||
           mode == BrushPaintMode::WaterColor || mode == BrushPaintMode::Marker;
}

// O modo que o traço usa de fato, dados o modo do pincel e a cor ativa.
[[nodiscard]] inline BrushPaintMode StrokePaintMode(BrushPaintMode mode, Color32 color) noexcept {
    const bool erases = (color.a == 0) && ErasesWithTransparentColor(mode);
    return erases ? BrushPaintMode::Eraser : mode;
}

// O pincel usa o patch de tinta: só nos modos que pintam com a cor ativa e com a opção ligada.
[[nodiscard]] inline bool UsesCarryInk(const BrushParams& params) noexcept {
    return params.carry_ink && SupportsCarryInk(params.mode);
}

// F21h: a tinta molhada vale nos modos que pegam tinta da tela (os mesmos do patch da F21f).
[[nodiscard]] inline bool UsesWetPaint(const BrushParams& params) noexcept {
    return params.wet_paint && SupportsCarryInk(params.mode);
}

// F21g: modos em que as cerdas carimbam (dedo e desfoque têm caminhos próprios de arraste).
[[nodiscard]] inline bool SupportsBristles(BrushPaintMode mode) noexcept {
    return mode == BrushPaintMode::Color || mode == BrushPaintMode::Brush ||
           mode == BrushPaintMode::WaterColor || mode == BrushPaintMode::Marker ||
           mode == BrushPaintMode::Eraser || mode == BrushPaintMode::BinaryPen;
}

// Cerdas ligadas com uma contagem válida no modo atual.
[[nodiscard]] inline bool UsesBristles(const BrushParams& params) noexcept {
    return params.bristle_count > 0 && SupportsBristles(params.mode);
}

inline constexpr double kMaxHueJitterDeg = 180;

[[nodiscard]] inline bool HasColorJitter(const BrushParams& params) noexcept {
    return params.color_hue_jitter_deg > 0 || params.color_saturation_jitter > 0 || params.color_value_jitter > 0;
}

// A borda só envolve tinta: borracha, desfoque e dedo não têm silhueta própria para contornar.
[[nodiscard]] inline bool SupportsBorder(BrushPaintMode mode) noexcept {
    return mode == BrushPaintMode::Color || mode == BrushPaintMode::Brush ||
           mode == BrushPaintMode::WaterColor || mode == BrushPaintMode::Marker ||
           mode == BrushPaintMode::BinaryPen;
}

[[nodiscard]] inline bool UsesBorder(const BrushParams& params, BrushPaintMode effective_mode) noexcept {
    return params.border.Enabled() && params.border.Opacity() > 0 && SupportsBorder(effective_mode);
}

} // namespace Draw
