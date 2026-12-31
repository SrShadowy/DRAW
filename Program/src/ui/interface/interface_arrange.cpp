// Mudar peças de lugar dentro de uma InterfaceSpec: zonas, abas e janelinhas soltas. Só valores: quem
// mostra é a janela (live_shell).
#include "interface_spec.hpp"

#include <algorithm>

namespace Draw::Zones {

const QStringList& ColorTabPieces() {
    static const QStringList pieces{QStringLiteral("cor"), QStringLiteral("naveg"), QStringLiteral("recentes")};
    return pieces;
}

int InterfaceSpec::IndexOfZoneWith(const QString& piece) const {
    for (int i = 0; i < kZoneCount; ++i) {
        if (zones[static_cast<size_t>(i)].pieces.contains(piece)) {
            return i;
        }
    }
    return -1;
}

int InterfaceSpec::IndexOfFloatingWith(const QString& piece) const {
    const auto found = std::find_if(floating.begin(), floating.end(), [&piece](const FloatingGroup& group) {
        return group.pieces.contains(piece);
    });
    return found == floating.end() ? -1 : static_cast<int>(found - floating.begin());
}

bool InterfaceSpec::Shows(const QString& piece) const {
    const int zone = IndexOfZoneWith(piece);
    return (zone >= 0 && zones[static_cast<size_t>(zone)].on) || IndexOfFloatingWith(piece) >= 0;
}

QStringList* InterfaceSpec::ListWith(const QString& piece) {
    if (const int zone = IndexOfZoneWith(piece); zone >= 0) {
        return &zones[static_cast<size_t>(zone)].pieces;
    }
    const int group = IndexOfFloatingWith(piece);
    return group >= 0 ? &floating[static_cast<size_t>(group)].pieces : nullptr;
}

void InterfaceSpec::Remove(const QString& piece) {
    while (QStringList* list = ListWith(piece)) {
        const qsizetype index = list->indexOf(piece);
        // Saiu a primeira aba da caixa: a seguinte passa a ser a primeira.
        if (!tabbed.contains(piece) && index + 1 < list->size()) {
            tabbed.remove(list->at(index + 1));
        }
        list->removeAt(index);
    }
    tabbed.remove(piece);
    std::erase_if(floating, [](const FloatingGroup& group) { return group.pieces.isEmpty(); });
}

void InterfaceSpec::InsertInto(QStringList& list, const QString& piece, int at) const {
    qsizetype index = at < 0 ? list.size() : std::min<qsizetype>(at, list.size());
    while (index < list.size() && tabbed.contains(list[index])) {
        ++index;   // no meio de uma caixa com abas: vai para depois dela
    }
    list.insert(index, piece);
}

void InterfaceSpec::Place(const QString& piece, ZoneId zone, int at) {
    ZoneSpec& target = At(zone);
    const int before = static_cast<int>(target.pieces.indexOf(piece));
    int index = at < 0 ? static_cast<int>(target.pieces.size()) : at;
    if (before >= 0 && before < index) {
        --index;   // a própria peça sai da lista antes de voltar
    }
    Remove(piece);
    target.on = true;
    InsertInto(target.pieces, piece, index);
    homes.remove(piece);
}

void InterfaceSpec::PlaceAll(const QStringList& pieces, ZoneId zone, int at) {
    const QSet<QString> tabs = tabbed;
    QString previous;
    for (const QString& piece : pieces) {
        if (previous.isEmpty()) {
            Place(piece, zone, at);
        } else if (tabs.contains(piece)) {
            PlaceInTab(piece, previous);
        } else {
            Place(piece, zone, static_cast<int>(At(zone).pieces.indexOf(previous)) + 1);
        }
        previous = piece;
    }
}

void InterfaceSpec::PlaceInTab(const QString& piece, const QString& onto) {
    if (piece == onto || !ListWith(onto)) {
        return;
    }
    const int from = IndexOfZoneWith(piece);
    Remove(piece);
    QStringList& list = *ListWith(onto);
    InsertInto(list, piece, static_cast<int>(list.indexOf(onto)) + 1);
    tabbed.insert(piece);
    KeepHome(piece, from);
}

void InterfaceSpec::PlaceBesideTab(const QString& piece, const QString& beside, bool after) {
    if (piece == beside || !ListWith(beside)) {
        return;
    }
    const int from = IndexOfZoneWith(piece);
    Remove(piece);
    QStringList& list = *ListWith(beside);
    list.insert(list.indexOf(beside) + (after ? 1 : 0), piece);
    // Antes da primeira da caixa, quem chegou vira a primeira, e a outra passa a ser aba.
    const bool becomes_first = !after && !tabbed.contains(beside);
    tabbed.insert(becomes_first ? beside : piece);
    KeepHome(piece, from);
}

void InterfaceSpec::PlaceInColor(const QString& piece, const QString& beside, bool after) {
    QStringList order = color_tabs.isEmpty() ? ColorTabPieces() : color_tabs;
    if (piece == beside || !order.contains(piece) || !order.contains(beside)) {
        return;
    }
    if (piece != ColorTabPieces().front()) {
        Remove(piece);   // quem não está em lugar nenhum volta a ser aba da Cor
        homes.remove(piece);
    }
    order.removeAll(piece);
    order.insert(order.indexOf(beside) + (after ? 1 : 0), piece);
    color_tabs = order == ColorTabPieces() ? QStringList() : order;
}

// Numa zona, a casa é ali mesmo; numa janelinha, é a zona de onde o painel veio.
void InterfaceSpec::KeepHome(const QString& piece, int from) {
    if (IndexOfZoneWith(piece) >= 0) {
        homes.remove(piece);
    } else if (from >= 0) {
        homes[piece] = static_cast<ZoneId>(from);
    }
}

void InterfaceSpec::PlaceInFloating(const QString& piece, const QString& neighbour, bool after) {
    const int from = IndexOfZoneWith(piece);
    if (piece == neighbour || IndexOfFloatingWith(neighbour) < 0) {
        return;
    }
    Remove(piece);
    QStringList& list = floating[static_cast<size_t>(IndexOfFloatingWith(neighbour))].pieces;
    InsertInto(list, piece, static_cast<int>(list.indexOf(neighbour)) + (after ? 1 : 0));
    if (from >= 0) {
        homes[piece] = static_cast<ZoneId>(from);
    }
}

void InterfaceSpec::Float(const QStringList& pieces, const QRect& rect, bool own_window) {
    const QSet<QString> tabs = tabbed;
    FloatingGroup group{{}, rect, own_window};
    for (const QString& piece : pieces) {
        if (const int from = IndexOfZoneWith(piece); from >= 0) {
            homes[piece] = static_cast<ZoneId>(from);
        }
        Remove(piece);
        if (!group.pieces.isEmpty() && tabs.contains(piece)) {
            tabbed.insert(piece);
        }
        group.pieces << piece;
    }
    if (!group.pieces.isEmpty()) {
        floating.push_back(std::move(group));
    }
}

void InterfaceSpec::ReturnHome(const QStringList& pieces) {
    for (const QString& piece : pieces) {
        const auto home = homes.constFind(piece);
        if (home != homes.constEnd()) {
            Place(piece, *home);
        } else {
            Remove(piece);
        }
    }
}

bool InterfaceSpec::SameDesign(const InterfaceSpec& other) const {
    return theme == other.theme && SameLayout(other);
}

bool InterfaceSpec::SameLayout(const InterfaceSpec& other) const {
    InterfaceSpec copy = *this;
    copy.CopyLayoutFrom(other);
    return copy == *this;
}

void InterfaceSpec::CopyLayoutFrom(const InterfaceSpec& other) {
    InterfaceSpec copy = other;
    copy.name = name;
    copy.based_on = based_on;
    copy.factory_key = factory_key;
    copy.theme = theme;
    *this = std::move(copy);
}

} // namespace Draw::Zones
