#pragma once

// F34b — ícones de identificação do preset. As chaves são estáveis e vão no META do `.drawbrush`;
// trocar a arte de um SVG não troca a chave. Vazia = a amostra do traço de sempre.
#include "../tool_panels/tool_palette.hpp"
#include "../common/ui_text.hpp"

#include <optional>
#include <string>

namespace Draw {

struct BrushIconOption {
    const char* key;
    const char* label;
    ToolId tool;
};

inline constexpr BrushIconOption kBrushIconOptions[] = {
    {"brush", QT_TRANSLATE_NOOP("Draw::UiText", "Pincel"), ToolId::Brush},
    {"pen", QT_TRANSLATE_NOOP("Draw::UiText", "Caneta"), ToolId::Pen},
    {"pencil", QT_TRANSLATE_NOOP("Draw::UiText", "Lápis"), ToolId::BinaryPen},
    {"airbrush", QT_TRANSLATE_NOOP("Draw::UiText", "Aerógrafo"), ToolId::Airbrush},
    {"blend", QT_TRANSLATE_NOOP("Draw::UiText", "Borrão"), ToolId::Smudge},
    {"eraser", QT_TRANSLATE_NOOP("Draw::UiText", "Borracha"), ToolId::Eraser},
    {"water", QT_TRANSLATE_NOOP("Draw::UiText", "Aquarela"), ToolId::Water},
    {"bucket", QT_TRANSLATE_NOOP("Draw::UiText", "Balde"), ToolId::Bucket},
    {"wand", QT_TRANSLATE_NOOP("Draw::UiText", "Varinha"), ToolId::SelectWand},
    {"liquify", QT_TRANSLATE_NOOP("Draw::UiText", "Liquify"), ToolId::Liquify},
};

// F34b: entradas especiais do combo "Ícone" (não são chaves do META; nunca vão para o preset).
inline constexpr char kBrushIconPickData[] = "@pick";     // "Importar imagem..."
inline constexpr char kBrushIconDrawData[] = "@draw";     // "Desenhar ícone..."
inline constexpr char kBrushIconImageData[] = "@image";   // a imagem do pincel, importada ou desenhada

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
