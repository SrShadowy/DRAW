#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include <string>
#include <vector>

namespace Draw {

// Leitor de documentos Krita (.kra): arquivo ZIP com maindoc.xml e camadas em tiles LZF/NONE.
// Suporta RGBA/RGBA16/GRAYA/GRAYA16, pastas, modos de mesclagem, opacidade e máscaras.
class KraReader {
public:
    // `unsupported` (opcional) recebe uma linha por item do arquivo que ficou de fora: camadas que
    // não são de pintura (vetor, filtro, preenchimento, clone, arquivo) e máscaras que não são a
    // de transparência. O resto do documento abre normalmente.
    static Status LoadFromFile(const std::string& filepath, Canvas& out_canvas,
                               std::vector<std::string>* unsupported = nullptr);
};

} // namespace Draw
