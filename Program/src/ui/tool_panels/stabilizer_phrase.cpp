#include "stabilizer_phrase.hpp"

#include "../common/ui_text.hpp"

namespace Draw {

QString StabilizerPhrase(StabilizerLevel level) {
    if (level == StabilizerLevel::Off) {
        return UiText::tr("A linha sai como a mão fez");
    }
    if (level <= StabilizerLevel::L5) {
        return UiText::tr("Tira o tremor leve");
    }
    if (level <= StabilizerLevel::L10) {
        return UiText::tr("Linha firme, com um pouco de atraso");
    }
    if (level <= StabilizerLevel::L15) {
        return UiText::tr("Curvas lisas; a linha vem atrás da mão");
    }
    return UiText::tr("Traço bem lento, para contornos longos");
}

} // namespace Draw
