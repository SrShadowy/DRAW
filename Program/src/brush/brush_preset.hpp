#pragma once

#include "brush_param_catalog.hpp"
#include "brush_params.hpp"
#include "texture_recipe.hpp"
#include "tip_recipe.hpp"
#include "../core/base/tool_category.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <memory>
#include <utility>
#include <vector>

namespace Draw {

// F40: teto de organização por pincel (entrada não confiável também é limitada na leitura).
inline constexpr std::size_t kBrushPresetMaxTags = 16;
inline constexpr std::size_t kBrushTagMaxChars = 32;
// F34b: chave estável do ícone de identificação do tema (entrada não confiável também é limitada).
inline constexpr std::size_t kBrushIconKeyMaxChars = 32;
// F34b: imagem própria do ícone (PNG/JPG/SVG crus), com o mesmo teto na importação e na leitura.
inline constexpr std::size_t kBrushPresetMaxIconBytes = 256u * 1024u;
// F34f: atalho de teclado do pincel (texto PortableText); entrada não confiável também é limitada.
inline constexpr std::size_t kBrushShortcutMaxChars = 64;
// F40d: id da textura da biblioteca compartilhada (o .drawbrush ainda embute uma cópia).
inline constexpr std::size_t kBrushTextureLibraryIdMaxChars = 64;

// "a, b ,,c" -> {"a", "b", "c"}; espaços nas pontas saem, vazias e repetidas são descartadas.
inline std::vector<std::string> ParseBrushTags(const std::string& text) {
    std::vector<std::string> tags;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::size_t end = (comma == std::string::npos) ? text.size() : comma;
        std::size_t first = start;
        std::size_t last = end;
        while (first < last && (text[first] == ' ' || text[first] == '\t' || text[first] == '\n')) {
            ++first;
        }
        while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t' || text[last - 1] == '\n')) {
            --last;
        }
        if (last > first) {
            std::string tag = text.substr(first, last - first);
            if (tag.size() <= kBrushTagMaxChars &&
                std::find(tags.begin(), tags.end(), tag) == tags.end()) {
                tags.push_back(std::move(tag));
                if (tags.size() >= kBrushPresetMaxTags) {
                    break;
                }
            }
        }
        if (comma == std::string::npos) {
            break;
        }
        start = comma + 1;
    }
    return tags;
}

inline std::string JoinBrushTags(const std::vector<std::string>& tags) {
    std::string out;
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += tags[i];
    }
    return out;
}

struct BrushPreset {
    std::string id;
    std::string name = "Novo Pincel";
    std::string category = "Pintura"; // "Caneta", "Pintura", "Efeitos", "Custom"
    // F40: sub-ferramenta da paleta em que o pincel aparece. Ausente no arquivo antigo = Brush.
    ToolCategory tool_category = ToolCategory::Brush;
    // F40: tags livres para busca/agrupamento; não mudam o traço nem a pintura.
    std::vector<std::string> tags;
    // F34b: ícone de identificação opcional (id estável de um ícone do tema). Vazio = a amostra
    // do traço de sempre. Não pinta e não muda o traço.
    std::string icon_key;
    // F34b: imagem própria do ícone (bytes crus de PNG/JPG/SVG). Vai no chunk ICON do
    // `.drawbrush`; a chave do tema tem prioridade se as duas vierem preenchidas.
    std::vector<uint8_t> icon_image;
    // F34f: atalho de teclado do pincel (PortableText do QKeySequence, ex.: "Ctrl+Alt+9"). Vazio =
    // sem atalho. Vai no META do `.drawbrush`; não muda o traço (I8).
    std::string toolbar_shortcut;
    BrushParams params;
    std::string tip_image_path; // Caminho de arquivo caso importado do disco
    // Ponta animada (.gih importado): um PNG por quadro, o 1º igual a tip_image_path.
    std::vector<std::string> tip_frame_paths;
    // F19: máscara da textura de padrão já processada (PNG cinza, 255 − valor, como as pontas).
    std::string texture_path;
    // F40d: textura da biblioteca compartilhada usada por este pincel ("" = só a embutida).
    std::string texture_library_id;
    // Editor, bloco 2: como a textura foi feita (imagem ajustável ou procedural), para reeditar.
    // Fonte Baked = só a máscara de texture_path (o de antes; nada a mais no JSON).
    TextureRecipe texture_recipe;
    // Editor, bloco 3: ponta gerada por código (Baked = imagem/desenho/redonda, o de antes).
    TipRecipe tip_recipe;
    // F21c: controles do painel da ferramenta escondidos NESTE pincel. Vazio = todos aparecem (o de
    // antes); para esconder todos, a lista traz todos os controles. Não muda o traço (I8).
    std::vector<BrushParamId> tool_panel_hidden;
    bool is_builtin = false;
};

} // namespace Draw
