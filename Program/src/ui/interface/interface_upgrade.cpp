#include "interface_upgrade.hpp"

#include "interface_spec.hpp"
#include <algorithm>
#include <vector>

namespace Draw::Zones {

namespace {

// Zonas de fábrica que mudaram de peças. A cópia que ainda tem todas as antigas, sem nenhuma mudança,
// ganha as novas; quem já arrumou as suas fica com elas.
struct OldZone {
    ZoneId id;
    QStringList pieces;
};

struct ReplacedZones {
    int revision;   // a partir de qual as antigas só existem se a pessoa as montou assim
    const char* factory;
    std::vector<OldZone> zones;   // mudam juntas: uma peça pode passar de uma para a outra
};

const std::vector<ReplacedZones>& AllReplacedZones() {
    static const QStringList essential_top{"menu", "esp1", "abas", "esp2", "interface", "imers"};
    static const std::vector<ReplacedZones> all{
        {1, "estudio", {{ZoneId::Top1, {"menub", "abas", "esp1", "tam", "opa", "esp2", "interface", "desf", "imers"}}}},
        {2, "estudio", {{ZoneId::Top1, {"menub", "abas", "pinc", "tam", "opa", "suav", "interface", "desf", "imers"}}}},
        {2, "imersivo",
         {{ZoneId::Top1, {"menub", "abas", "esp1", "pinceis", "tam", "opa", "cor", "esp2", "desf", "interface"}}}},
        {2, "essencial", {{ZoneId::Top1, essential_top}, {ZoneId::Top2, {"desf", "tam", "opa"}}}},
        {3, "essencial", {{ZoneId::Top1, essential_top}, {ZoneId::Top2, {"desf", "tam", "opa", "suav"}}}},
        {3, "essencial",
         {{ZoneId::Left2, {}}, {ZoneId::Right2, {"pinceis", "basico", "mais", "hist", "rasc", "naveg"}}}},
        {4, "estudio",
         {{ZoneId::Top1, {"menub", "abas", "pinc", "atual", "tam", "opa", "suav", "interface", "desf", "imers"}}}},
        {4, "essencial", {{ZoneId::Top2, {"atual", "tam", "opa", "suav"}}}},
        {4, "imersivo",
         {{ZoneId::Top1, {"menub", "abas", "esp1", "pinceis", "tam", "opa", "suav", "cor", "esp2", "desf", "interface"}}}},
        {5, "classico", {{ZoneId::Top3, {"abas"}}}},
        {5, "estudio",
         {{ZoneId::Top1, {"menub", "abas", "pinc", "atual", "tam", "opa", "suav", "ferr", "interface", "desf", "imers"}}}},
        {5, "essencial", {{ZoneId::Top1, {"menu", "esp1", "abas", "esp2", "interface", "desf", "imers"}}}},
        {5, "essencial", {{ZoneId::Top2, {"atual", "tam", "opa", "suav", "ferr"}}}},
        {5, "imersivo",
         {{ZoneId::Top1,
           {"menub", "abas", "esp1", "pinceis", "tam", "opa", "suav", "ferr", "cor", "esp2", "desf", "interface"}}}},
    };
    return all;
}

bool CanAdopt(const InterfaceSpec& spec, const InterfaceSpec& factory, const ReplacedZones& change) {
    QStringList old_pieces;
    for (const OldZone& old : change.zones) {
        if (spec.At(old.id).pieces != old.pieces) {
            return false;
        }
        old_pieces += old.pieces;
    }
    // Peça nova que a pessoa já pôs em outro lugar não pode aparecer duas vezes.
    return std::none_of(change.zones.begin(), change.zones.end(), [&](const OldZone& old) {
        const QStringList& fresh = factory.At(old.id).pieces;
        return std::any_of(fresh.begin(), fresh.end(), [&](const QString& id) {
            return !old_pieces.contains(id) && (spec.IndexOfZoneWith(id) >= 0 || spec.IndexOfFloatingWith(id) >= 0);
        });
    });
}

} // namespace

void AdoptNewZones(InterfaceSpec& spec, int revision) {
    for (const ReplacedZones& change : AllReplacedZones()) {
        const InterfaceSpec& factory = *FindFactory(QString::fromLatin1(change.factory));
        if (revision >= change.revision || !CanAdopt(spec, factory, change)) {
            continue;
        }
        for (const OldZone& old : change.zones) {
            ZoneSpec& zone = spec.At(old.id);
            if (old.pieces.isEmpty()) {
                zone = factory.At(old.id);   // zona que não existia: vem com o tamanho e o modo dela
            } else {
                zone.pieces = factory.At(old.id).pieces;
            }
        }
    }
}

} // namespace Draw::Zones
