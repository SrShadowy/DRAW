#pragma once

// F34b — ícones de identificação do preset. As chaves são estáveis e vão no META do `.drawbrush`;
// trocar a arte de um SVG não troca a chave. Vazia = a amostra do traço de sempre.
#include "../tool_panels/tool_palette.hpp"

#include <optional>
#include <string>

namespace Draw {

struct BrushIconOption {
    const char* key;
    const char* label;
    ToolId tool;
};

inline constexpr BrushIconOption kBrushIconOptions[] = {
    {"brush", "Pincel", ToolId::Brush},
    {"pen", "Caneta", ToolId::Pen},
    {"pencil", "Lápis", ToolId::BinaryPen},
    {"airbrush", "Aerógrafo", ToolId::Airbrush},
    {"blend", "Borrão", ToolId::Smudge},
    {"eraser", "Borracha", ToolId::Eraser},
    {"water", "Aquarela", ToolId::Water},
    {"bucket", "Balde", ToolId::Bucket},
    {"wand", "Varinha", ToolId::SelectWand},
    {"liquify", "Liquify", ToolId::Liquify},
};

// F34b: entradas especiais do combo "Ícone" (não são chaves do META; nunca vão para o preset).
inline constexpr char kBrushIconPickData[] = "@pick";     // "Importar imagem..."
inline constexpr char kBrushIconImageData[] = "@image";   // a imagem já importada

inline std::optional<ToolId> PresetIconTool(const std::string& key) {
    if (key.empty()) {
        return std::nullopt;
    }
    for (const auto& option : kBrushIconOptions) {
        if (key == option.key) {
            return option.tool;
        }
    }
    return std::nullopt;   // chave desconhecida: cai na amostra do traço
}

} // namespace Draw
