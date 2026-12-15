#include "kra_node_labels.hpp"
#include <utility>

namespace Draw {

// Nome para a pessoa do tipo de nó do Krita que o DRAW não abre. Tipo desconhecido sai como veio.
std::string KraNodeKindLabel(const std::string& nodetype) {
    static const std::pair<const char*, const char*> kLabels[] = {
        {"shapelayer", "camada vetorial"},
        {"adjustmentlayer", "camada de filtro"},
        {"generatorlayer", "camada de preenchimento"},
        {"clonelayer", "camada clone"},
        {"filelayer", "camada de arquivo"},
        {"filtermask", "máscara de filtro"},
        {"transformmask", "máscara de transformação"},
        {"selectionmask", "máscara de seleção"},
        {"colorizemask", "máscara de colorização"},
        {"transparencymask", "segunda máscara de transparência"},
    };
    for (const auto& [type, label] : kLabels) {
        if (nodetype == type) {
            return label;
        }
    }
    return nodetype;
}

} // namespace Draw
