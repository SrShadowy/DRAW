#pragma once

// Cópias gravadas de uma interface de fábrica que depois mudou.

namespace Draw::Zones {

struct InterfaceSpec;

// Sobe quando uma interface de fábrica muda e as cópias intactas dela devem mudar junto.
inline constexpr int kInterfaceRevision = 4;

// `revision`: a que estava no arquivo. Zona que a pessoa arrumou fica como está.
void AdoptNewZones(InterfaceSpec& spec, int revision);

} // namespace Draw::Zones
