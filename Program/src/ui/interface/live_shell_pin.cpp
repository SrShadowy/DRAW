// Prender e soltar uma zona pelo alfinete dela.
#include "live_shell.hpp"

namespace Draw::Zones {

PinState LiveShell::PinOf(ZoneId id) const {
    const ZoneSpec& zone = spec_.At(id);
    if (!zone.on || editing_) {
        return PinState::None;
    }
    if (immersive_) {
        // Numa interface que já vive nas bordas o Tab mostra tudo: não há o que prender.
        return LivesHidden() ? PinState::None : zone.pinned_in_immersive ? PinState::Held : PinState::Free;
    }
    switch (zone.mode) {
    case ZoneMode::Drawer:
    case ZoneMode::Edge:
        return zone.pinned ? PinState::Held : PinState::Free;
    case ZoneMode::Fixed:
        return Frame(id).HoldsPanels() ? PinState::Held : PinState::None;
    case ZoneMode::Floating:
        break;
    }
    return PinState::None;
}

void LiveShell::TogglePin(ZoneId id) {
    ZoneSpec& zone = spec_.At(id);
    const bool releases = PinOf(id) == PinState::Held;
    if (immersive_) {
        zone.pinned_in_immersive = !releases;
    } else if (zone.mode == ZoneMode::Fixed) {
        zone.mode = ZoneMode::Drawer;
        zone.pinned = false;
    } else {
        zone.pinned = !releases;
    }
    // Solta, continua aberta até a caneta sair de perto.
    open_[static_cast<size_t>(id)] = releases;
    Relayout();
    if (releases) {
        frames_[static_cast<size_t>(id)]->raise();
        away_timer_.start();
    }
    emit arrangementChanged();
}

} // namespace Draw::Zones
