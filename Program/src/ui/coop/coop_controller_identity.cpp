// CoopController: identidade do usuario (apelido e ultimo endereco) em settings.bin (F9a).
// Separado de coop_controller.cpp (teto G5).

#include "coop_controller.hpp"
#include "../main_window/startmain.h"

#include <optional>

namespace Draw {

void CoopController::PersistCoopIdentity(bool with_address) {
    // F9a: settings.bin e a unica fonte; mescla com o disco para nao apagar preferencias de
    // outra instancia. Criar sala grava so o apelido (nao ha endereco de destino a recordar).
    std::optional<std::string> address;
    if (with_address) {
        address = last_join_address_.toStdString();
    }
    window_.SettingsStore().UpdateCoopIdentity(last_nick_.toStdString(), address);
}

} // namespace Draw
