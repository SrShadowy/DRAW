#pragma once

#include "../core/canvas.hpp"
#include "../core/types.hpp"
#include <string>

namespace Draw {

// Leitor de documentos Krita (.kra): arquivo ZIP com maindoc.xml e camadas em tiles LZF/NONE.
// Suporta RGBA/RGBA16/GRAYA/GRAYA16, pastas, modos de mesclagem, opacidade e máscaras.
class KraReader {
public:
    static Status LoadFromFile(const std::string& filepath, Canvas& out_canvas);
};

} // namespace Draw
