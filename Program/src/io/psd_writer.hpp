#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include "psd_format.hpp"
#include <string>
#include <vector>

namespace Draw {

// O que o PSD não guarda deste documento (para avisar antes de salvar).
struct PsdCompatibilityReport {
    bool is_fully_representable = true;
    bool too_large = false;   // não cabe na variante (PSD: lado acima de 30000 px, só o PSB)
    std::vector<std::string> warnings;
};

struct PsdWriteOptions {
    PsdVariant variant = PsdVariant::Psd;
    // O DRAW pinta em 8 bits: os mesmos valores em 16, para continuar o trabalho num programa de 16.
    bool sixteen_bits = false;
};

// Gravador de PSD e PSB (RGB, 8 ou 16 bits): camadas, pastas, modos, opacidade (a de preenchimento
// nos modos de luz, como o SAI), recorte, visibilidade, trava de transparência, máscaras, contorno
// (como Traçado externo), nomes Unicode, DPI e a imagem achatada (com alfa, sem o papel). Escrita atômica com backup.
class PsdWriter {
public:
    static Status SaveToFile(const std::string& filepath, const Canvas& canvas, const PsdWriteOptions& options = {});
    static PsdCompatibilityReport CheckCompatibility(const Canvas& canvas, PsdVariant variant = PsdVariant::Psd);
};

} // namespace Draw
