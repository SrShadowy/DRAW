#pragma once

#include "../../brush/brush_preset.hpp"
#include "../../core/effects/gradient_ramp.hpp"
#include <QImage>
#include <QString>
#include <QStringList>
#include <optional>
#include <string>
#include <vector>

namespace Draw {

// Importar pincéis de outros programas (SPEC-005 .abr, SPEC-006 .gbr/.gih/.kpp): cada ponta vira um
// preset "Custom" com a máscara em memória (F21i: o armazenamento a guarda no .drawbrush; nada é
// gravado em tips/). Nada aqui toca no BrushManager nem no disco: quem chama decide.

inline constexpr int kImportMaxBrushSizePx = 5000;   // mesmo teto do redimensionar pelo teclado
inline constexpr int kImportMinSpacingPercent = 1;
inline constexpr int kImportMaxSpacingPercent = 1000;   // = kMaxSpacing do coop (spray espaça pela área)
inline constexpr int kImportDefaultSpacingPercent = 25;
inline constexpr int kPercentScale = 100;
inline constexpr std::size_t kMaxImportedTipFrames = 32;   // mesmo teto do coop (kMaxTipFrames)

struct BrushImportReport {
    bool ok = false;
    QString error;                     // motivo da recusa, ou aviso quando ok (ex.: arquivo truncado)
    std::vector<BrushPreset> presets;  // prontos para BrushManager::AddPresets
    std::vector<GradientPreset> gradients;   // F55: os do pacote .drawbrushes
    int skipped_computed = 0;          // pincéis paramétricos sem ponta (.abr tipo 1)
    int skipped_invalid = 0;           // pontas corrompidas, ausentes ou em formato não suportado
};

// F17: variação de carimbo traduzida do programa de origem (padrão = sem variação).
struct ImportedVariation {
    double scatter{};                  // em diâmetros
    int dab_count = 1;
    double size_jitter{};
    double opacity_jitter{};
    double rotation_jitter_deg{};
    bool airbrush = false;             // F19
    double airbrush_rate = kDefaultAirbrushRate;
};

// F19: textura de padrão traduzida (imagem já processada por PatternToTextureImage).
struct ImportedTexture {
    QImage image;                      // nula = sem textura
    BrushTextureMode mode = BrushTextureMode::Multiply;
    double strength = 1;
    double min_strength_ratio = 1;
};

// F18: modo Sketch (ligações entre pontos do traço) traduzido do programa de origem.
struct ImportedSketch {
    bool enabled = false;
    double line_width = 1;
    double offset{};
    double density = 1;
    bool magnetify = true;
    bool link_previous = true;
};

// Uma ponta já decodificada, antes de virar PNG + preset.
struct ImportedTip {
    std::string name;                  // vazio -> "<arquivo> NNN"
    QImage image;                      // nula -> preset sem ponta (ponta redonda do DRAW)
    std::optional<double> spacing;     // fração do diâmetro; vazio -> 25%
    std::optional<double> size_px;     // vazio -> maior lado da imagem
    std::vector<QImage> extra_frames;  // .gih: quadros 2..N (até kMaxImportedTipFrames no total)
    ImportedVariation variation;
    ImportedSketch sketch;
    ImportedTexture texture;
    std::optional<double> min_size_ratio;      // tamanho com pressão zero (curva de pressão)
    std::optional<double> min_density_ratio;   // opacidade com pressão zero
};

// Formatos aceitos, para o diálogo de arquivo.
[[nodiscard]] QString BrushImportFileFilter();
// Despacha pela extensão (.abr, .gbr, .gih, .kpp, .bundle).
[[nodiscard]] BrushImportReport ImportBrushFile(const QString& path);

// Cinza = 255 − cobertura, opaco: o BrushTipFromImageFile devolve exatamente a cobertura.
[[nodiscard]] QImage CoverageToGrayImage(int width, int height, const uint8_t* coverage);
// .gbr ou .gih em memória (também usado para a ponta embutida num .kpp). .gih: todos os quadros
// (até kMaxImportedTipFrames), sorteados por carimbo.
bool DecodeGimpBrush(const uint8_t* data, std::size_t size, bool is_pipe, ImportedTip& out, QString& error);
// Converte as pontas e acrescenta os presets ao relatório (ok = há presets).
void AppendTipPresets(const std::vector<ImportedTip>& tips, const QString& source_path, BrushImportReport& report);

} // namespace Draw
