#pragma once

#include <QLockFile>
#include <QString>
#include <memory>
#include <vector>

namespace Draw {

/// Lugar do autosave de UMA janela do DRAW: pasta dos snapshots e diário. A trava dura o processo; a
/// de um processo que caiu é reconhecida como vencida. A primeira vaga usa os nomes de sempre.
struct AutosaveSlot {
    QString dir;
    QString journal;
    std::unique_ptr<QLockFile> lock;
};

/// Primeira vaga que nenhuma outra janela está usando (cria a pasta dela).
[[nodiscard]] AutosaveSlot TakeAutosaveSlot(const QString& app_data_dir);

/// Vagas com diário deixado por janelas que caíram, travadas para que só esta as recupere.
[[nodiscard]] std::vector<AutosaveSlot> TakeAbandonedSlots(const QString& app_data_dir);

} // namespace Draw
