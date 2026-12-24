#pragma once

#include "../base/types.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F55 — degradê com várias paradas. O preset guarda DE ONDE vem cada cor; na hora de pintar ele vira
// uma rampa (ResolvedGradientStop), só com números.
inline constexpr int kGradientPositionMax = 1000;   // posições em milésimos do arraste
inline constexpr size_t kMinGradientStops = 2;
inline constexpr size_t kMaxGradientStops = 16;
inline constexpr size_t kMaxGradientPresets = 64;     // cabem com folga no teto do settings.bin
inline constexpr size_t kMaxGradientNameBytes = 64;   // UTF-8
inline constexpr uint8_t kGradientOpaque = 255;

// Linear: do começo ao fim do arraste. Radial: do centro, onde o arraste começa, até a distância dele.
enum class GradientType : uint8_t { Linear = 0, Radial };
inline constexpr GradientType kMaxGradientType = GradientType::Radial;

enum class GradientColorSource : uint8_t { Fixed = 0, Primary, Secondary };
inline constexpr GradientColorSource kMaxGradientColorSource = GradientColorSource::Secondary;

struct GradientStop {
    uint16_t position = 0;                                   // 0 a kGradientPositionMax
    GradientColorSource source = GradientColorSource::Fixed;
    Color32 color;                                           // só com Fixed; sem alfa
    uint8_t opacity = kGradientOpaque;
    bool operator==(const GradientStop&) const = default;
};

struct GradientPreset {
    std::string name;
    std::vector<GradientStop> stops;   // em ordem de posição
    bool operator==(const GradientPreset&) const = default;
};

// O degradê em uso e os presets da pessoa. Os de fábrica não entram: vêm do programa.
struct GradientLibrary {
    GradientPreset active;
    GradientType type = GradientType::Linear;   // da ferramenta: trocar de preset não muda
    std::vector<GradientPreset> presets;
    GradientLibrary();   // em uso: o primeiro de fábrica
    bool operator==(const GradientLibrary&) const = default;
};

// O primeiro é o degradê de sempre: da cor principal para a secundária.
[[nodiscard]] const std::vector<GradientPreset>& FactoryGradients();

// Põe as paradas em ordem (as da mesma posição ficam na ordem em que estavam). false = não dá para usar.
[[nodiscard]] bool SanitizeGradient(GradientPreset& preset);
// Corta o que não serve e o que passa do teto. O degradê em uso inválido vira o de sempre.
void SanitizeGradients(GradientLibrary& library);

// Junta os presets que ainda não estão em `library` nem nos de fábrica. Um nome já usado por outro degradê
// ganha um número. Devolve quantos entraram.
int AddGradientPresets(GradientLibrary& library, const std::vector<GradientPreset>& incoming);

struct ResolvedGradientStop {
    double position = 0;   // 0 a 1
    Color32 color;
    double opacity = 1;
};
using GradientRamp = std::vector<ResolvedGradientStop>;

[[nodiscard]] GradientRamp ResolveGradient(const GradientPreset& preset, Color32 primary, Color32 secondary);

struct GradientSample {
    Color32 color;
    double opacity = 1;
};
// `ramp` em ordem e com pelo menos duas paradas. Antes da primeira vale a primeira; depois da última, a última.
[[nodiscard]] GradientSample SampleGradient(const GradientRamp& ramp, double t) noexcept;

} // namespace Draw
