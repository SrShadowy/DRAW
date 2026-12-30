#include "shortcut_registry.hpp"
#include <QAction>
#include <QString>
#include <algorithm>

namespace Draw {

namespace {

constexpr QKeySequence::SequenceFormat kStorageFormat = QKeySequence::PortableText;

bool ParseRecord(const ShortcutOverrideRecord& record, ShortcutAction& action,
                 ShortcutBinds& binds) {
    const auto found = ShortcutActionFromKey(record.action_key);
    if (!found) {
        return false;
    }
    for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
        const std::string& text = record.keys[slot];
        if (text.empty()) {
            binds[slot] = QKeySequence();
            continue;
        }
        binds[slot] = QKeySequence::fromString(QString::fromStdString(text), kStorageFormat);
        if (binds[slot].isEmpty()) {
            return false;   // texto corrompido: o registro inteiro e descartado (fica o padrao)
        }
    }
    action = *found;
    return true;
}

} // namespace

ShortcutRegistry::ShortcutRegistry() {
    ResetToDefaults();
}

ShortcutBinds ShortcutRegistry::DefaultBinds(ShortcutAction action) {
    const ShortcutActionInfo& info = InfoOf(action);
    ShortcutBinds binds;
    if (info.standard != QKeySequence::UnknownKey) {
        // Mesmas combinacoes que QAction::setShortcut(StandardKey) aplicava (as da plataforma).
        const QList<QKeySequence> platform = QKeySequence::keyBindings(info.standard);
        const size_t count = std::min(binds.size(), static_cast<size_t>(platform.size()));
        for (size_t slot = 0; slot < count; ++slot) {
            binds[slot] = platform[static_cast<qsizetype>(slot)];
        }
        return binds;
    }
    for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
        if (info.defaults[slot] != nullptr) {
            binds[slot] = QKeySequence::fromString(QString::fromLatin1(info.defaults[slot]),
                                                   kStorageFormat);
        }
    }
    return binds;
}

bool ShortcutRegistry::IsReserved(const QKeySequence& sequence) {
    if (sequence.isEmpty()) {
        return false;
    }
    // TAB (modo imersivo, F10) e Shift+TAB (foco reverso) sao do sistema; Espaco e consumido pelo
    // pan global do KeymapManager com qualquer modificador, entao nunca chegaria a uma acao.
    const Qt::Key key = sequence[0].key();
    return key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Space;
}

bool ShortcutRegistry::IsModifierOnlyKey(int key) noexcept {
    switch (key) {
        case Qt::Key_Shift:
        case Qt::Key_Control:
        case Qt::Key_Meta:
        case Qt::Key_Alt:
        case Qt::Key_AltGr:
        case Qt::Key_Super_L:
        case Qt::Key_Super_R:
        case Qt::Key_Hyper_L:
        case Qt::Key_Hyper_R:
        case Qt::Key_Mode_switch:
        case Qt::Key_CapsLock:
        case Qt::Key_NumLock:
        case Qt::Key_ScrollLock:
        case Qt::Key_unknown:
            return true;
        default:
            return false;
    }
}

const ShortcutBinds& ShortcutRegistry::Binds(ShortcutAction action) const noexcept {
    return binds_[static_cast<size_t>(action)];
}

QList<QKeySequence> ShortcutRegistry::ActiveSequences(ShortcutAction action) const {
    QList<QKeySequence> list;
    for (const auto& sequence : Binds(action)) {
        if (!sequence.isEmpty()) {
            list.append(sequence);
        }
    }
    return list;
}

std::optional<std::pair<ShortcutAction, size_t>> ShortcutRegistry::Locate(
    const QKeySequence& sequence) const {
    if (sequence.isEmpty()) {
        return std::nullopt;
    }
    for (size_t index = 0; index < binds_.size(); ++index) {
        for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
            if (binds_[index][slot] == sequence) {
                return std::make_pair(static_cast<ShortcutAction>(index), slot);
            }
        }
    }
    return std::nullopt;
}

std::optional<ShortcutAction> ShortcutRegistry::Find(const QKeySequence& sequence) const {
    const auto located = Locate(sequence);
    if (!located) {
        return std::nullopt;
    }
    return located->first;
}

ShortcutAssignResult ShortcutRegistry::Assign(ShortcutAction action, size_t slot,
                                              const QKeySequence& sequence) {
    if (slot >= kShortcutSlotsPerAction) {
        return {ShortcutAssignStatus::InvalidSequence, std::nullopt};
    }
    if (sequence.isEmpty()) {
        Clear(action, slot);
        return {};
    }
    if (sequence.count() != 1 || IsModifierOnlyKey(sequence[0].key())) {
        return {ShortcutAssignStatus::InvalidSequence, std::nullopt};
    }
    if (IsReserved(sequence)) {
        return {ShortcutAssignStatus::Reserved, std::nullopt};
    }
    const auto located = Locate(sequence);
    if (located && (located->first != action || located->second != slot)) {
        return {ShortcutAssignStatus::Conflict, located->first};
    }
    binds_[static_cast<size_t>(action)][slot] = sequence;
    return {};
}

void ShortcutRegistry::Clear(ShortcutAction action, size_t slot) {
    if (slot < kShortcutSlotsPerAction) {
        binds_[static_cast<size_t>(action)][slot] = QKeySequence();
    }
}

void ShortcutRegistry::ResetToDefaults() {
    for (size_t index = 0; index < binds_.size(); ++index) {
        binds_[index] = DefaultBinds(static_cast<ShortcutAction>(index));
    }
}

void ShortcutRegistry::ResetToDefaults(ShortcutAction action) {
    binds_[static_cast<size_t>(action)] = DefaultBinds(action);
}

std::vector<ShortcutOverrideRecord> ShortcutRegistry::ToOverrides() const {
    std::vector<ShortcutOverrideRecord> records;
    for (const auto& info : AllShortcutActions()) {
        const ShortcutBinds& binds = Binds(info.action);
        if (binds == DefaultBinds(info.action)) {
            continue;
        }
        ShortcutOverrideRecord record;
        record.action_key = info.key;
        for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
            record.keys[slot] = binds[slot].toString(kStorageFormat).toStdString();
        }
        records.push_back(std::move(record));
    }
    return records;
}

void ShortcutRegistry::ApplyOverrides(const std::vector<ShortcutOverrideRecord>& records) {
    ResetToDefaults();
    std::vector<std::pair<ShortcutAction, ShortcutBinds>> parsed;
    for (const auto& record : records) {
        ShortcutAction action{};
        ShortcutBinds binds;
        if (ParseRecord(record, action, binds)) {
            parsed.emplace_back(action, binds);
        }
    }
    // Duas passadas: primeiro esvazia toda acao personalizada, depois atribui. Assim uma
    // combinacao que o usuario MOVEU de uma acao para outra (S do Laco para a Caneta) nao e
    // recusada como conflito com o padrao que ele mesmo tirou.
    for (const auto& [action, binds] : parsed) {
        binds_[static_cast<size_t>(action)] = ShortcutBinds{};
    }
    const auto is_customized = [&parsed](ShortcutAction action) {
        return std::any_of(parsed.begin(), parsed.end(),
                           [action](const auto& entry) { return entry.first == action; });
    };
    for (const auto& [action, binds] : parsed) {
        const ShortcutBinds defaults = DefaultBinds(action);
        for (size_t slot = 0; slot < kShortcutSlotsPerAction; ++slot) {
            ShortcutAssignResult result = Assign(action, slot, binds[slot]);
            const auto located = Locate(binds[slot]);
            if (result.status == ShortcutAssignStatus::Conflict && located && !is_customized(located->first)) {
                Clear(located->first, located->second);   // o padrao de fabrica cede a tecla
                result = Assign(action, slot, binds[slot]);
            }
            // Recusado (conflito com outra personalizada, ou tecla reservada): o slot volta ao padrao
            // de fabrica, se este ainda estiver livre.
            if (!result.Ok()) {
                Assign(action, slot, defaults[slot]);
            }
        }
    }
}

void ShortcutActionBinder::Bind(ShortcutAction action, QAction* qaction,
                                const ShortcutRegistry& registry) {
    if (!qaction) {
        return;
    }
    bound_.emplace_back(action, QPointer<QAction>(qaction));
    qaction->setShortcuts(registry.ActiveSequences(action));
}

QAction* ShortcutActionBinder::Find(ShortcutAction action) const {
    for (const auto& [bound_action, qaction] : bound_) {
        if (bound_action == action && qaction) {
            return qaction;
        }
    }
    return nullptr;
}

std::optional<ShortcutAction> ShortcutActionBinder::ActionOf(const QAction* qaction) const {
    for (const auto& [action, bound_qaction] : bound_) {
        if (qaction && bound_qaction == qaction) {
            return action;
        }
    }
    return std::nullopt;
}

void ShortcutActionBinder::ApplyAll(const ShortcutRegistry& registry) const {
    for (const auto& [action, qaction] : bound_) {
        if (qaction) {
            qaction->setShortcuts(registry.ActiveSequences(action));
        }
    }
}

} // namespace Draw
