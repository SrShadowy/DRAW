#pragma once

#include "../core/canvas/canvas.hpp"
#include "../core/base/types.hpp"
#include <string>

namespace Draw {

// Leitor de documentos Adobe Photoshop (.psd, versão 1).
// Suporta modos RGB, Escala de Cinza, Indexado e CMYK (8 e 16 bits/canal),
// camadas, pastas, modos de mesclagem, opacidade, recorte, máscaras e imagem achatada.
class PsdReader {
public:
    static Status LoadFromFile(const std::string& filepath, Canvas& out_canvas);
};

} // namespace Draw
