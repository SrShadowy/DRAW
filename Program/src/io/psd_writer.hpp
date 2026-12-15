#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include <string>
#include <vector>

namespace Draw {

// O que o PSD não guarda deste documento (para avisar antes de salvar).
struct PsdCompatibilityReport {
    bool is_fully_representable = true;
    bool too_large = false;   // lado acima de 30000 px: só PSB, que o DRAW não grava
    std::vector<std::string> warnings;
};

// Gravador de PSD (versão 1, RGB, 8 bits): camadas, pastas, modos, opacidade (a de preenchimento
// nos modos de luz, como o SAI), recorte, visibilidade, trava de transparência, máscaras, nomes
// Unicode, DPI e a imagem achatada (com alfa, sem o papel). Escrita atômica com backup.
class PsdWriter {
public:
    static Status SaveToFile(const std::string& filepath, const Canvas& canvas);
    static PsdCompatibilityReport CheckCompatibility(const Canvas& canvas);
};

} // namespace Draw
