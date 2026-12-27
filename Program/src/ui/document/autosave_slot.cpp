#include "autosave_slot.hpp"
#include <QDir>
#include <QFile>
#include <utility>

namespace Draw {

namespace {

constexpr int kMaxSlots = 32;   // janelas do DRAW abertas ao mesmo tempo

AutosaveSlot MakeSlot(const QString& app_data_dir, int number) {
    const QString suffix = number == 1 ? QString() : QString("_%1").arg(number);
    AutosaveSlot slot;
    slot.dir = app_data_dir + "/autosave" + suffix;
    slot.journal = app_data_dir + "/session_journal" + suffix + ".json";
    slot.lock = std::make_unique<QLockFile>(slot.journal + ".lock");
    slot.lock->setStaleLockTime(0);   // vence só com a morte do processo, nunca pela idade
    return slot;
}

} // namespace

AutosaveSlot TakeAutosaveSlot(const QString& app_data_dir) {
    QDir().mkpath(app_data_dir);
    AutosaveSlot slot;
    for (int number = 1; number <= kMaxSlots; ++number) {
        slot = MakeSlot(app_data_dir, number);
        // Pasta sem permissão de escrita não é "ocupada": a próxima falharia igual.
        if (slot.lock->tryLock() || slot.lock->error() != QLockFile::LockFailedError) {
            break;
        }
    }
    QDir().mkpath(slot.dir);
    return slot;
}

std::vector<AutosaveSlot> TakeAbandonedSlots(const QString& app_data_dir) {
    std::vector<AutosaveSlot> taken;
    for (int number = 1; number <= kMaxSlots; ++number) {
        AutosaveSlot slot = MakeSlot(app_data_dir, number);
        if (QFile::exists(slot.journal) && slot.lock->tryLock()) {
            taken.push_back(std::move(slot));
        }
    }
    return taken;
}

} // namespace Draw
