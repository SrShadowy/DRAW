#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include "draw_io.hpp"
#include <string>

namespace Draw {

// Leitor de documentos Krita (.kra): arquivo ZIP com maindoc.xml e camadas em tiles LZF/NONE.
// Suporta RGBA/RGBA16/GRAYA/GRAYA16, pastas, modos de mesclagem, opacidade e máscaras.
class KraReader {
public:
    // `report` (opcional) recebe uma linha por item que ficou de fora (camadas que não são de
    // pintura, máscaras que não são a de transparência, cores que o DRAW não lê) e por item
    // danificado. O resto do documento abre normalmente.
    static Status LoadFromFile(const std::string& filepath, Canvas& out_canvas,
                               DrawLoadReport* report = nullptr);
};

} // namespace Draw
