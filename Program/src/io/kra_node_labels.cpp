#include "kra_node_labels.hpp"
#include "../core/base/ui_text_mark.hpp"
#include <utility>

namespace Draw {

// Nome para a pessoa do tipo de nó do Krita que o DRAW não abre. Tipo desconhecido sai como veio.
std::string KraNodeKindLabel(const std::string& nodetype) {
    static const std::pair<const char*, const char*> kLabels[] = {
        {"shapelayer", DRAW_UI_TEXT("Draw::UiText", "camada vetorial")},
        {"adjustmentlayer", DRAW_UI_TEXT("Draw::UiText", "camada de filtro")},
        {"generatorlayer", DRAW_UI_TEXT("Draw::UiText", "camada de preenchimento")},
        {"clonelayer", DRAW_UI_TEXT("Draw::UiText", "camada clone")},
        {"filelayer", DRAW_UI_TEXT("Draw::UiText", "camada de arquivo")},
        {"filtermask", DRAW_UI_TEXT("Draw::UiText", "máscara de filtro")},
        {"transformmask", DRAW_UI_TEXT("Draw::UiText", "máscara de transformação")},
        {"selectionmask", DRAW_UI_TEXT("Draw::UiText", "máscara de seleção")},
        {"colorizemask", DRAW_UI_TEXT("Draw::UiText", "máscara de colorização")},
        {"transparencymask", DRAW_UI_TEXT("Draw::UiText", "segunda máscara de transparência")},
    };
    for (const auto& [type, label] : kLabels) {
        if (nodetype == type) {
            return TranslateUiText("Draw::UiText", label);
        }
    }
    return nodetype;
}

} // namespace Draw
