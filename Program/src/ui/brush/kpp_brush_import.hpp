#pragma once

#include "brush_import.hpp"
#include <QByteArray>
#include <functional>

namespace Draw {

inline constexpr qint64 kKppMaxFileBytes = qint64{64} * 1024 * 1024;

// Preset do Krita (.kpp, SPEC-006 §4): PNG com o XML do preset no texto "preset". Do XML saem o
// nome, o espaçamento e a ponta (`brush_definition`); a ponta vem do recurso embutido em base64
// (Krita 5) ou, no formato antigo, de um arquivo com o mesmo nome ao lado do .kpp ou em ../brushes.
[[nodiscard]] BrushImportReport BuildKppPresets(const QString& kpp_path, const QString& tips_dir);

// Onde achar uma ponta não embutida, só pelo nome do arquivo ("hearts.gih"); vazio = não achou.
using KppTipLookup = std::function<QByteArray(const QString& file_name)>;

// Pontas ao lado do .kpp ou em ../brushes (layout das pastas de recursos e do .bundle extraído).
[[nodiscard]] KppTipLookup KppDiskTipLookup(const QString& kpp_dir);

// Núcleo sem disco: `lookup` vazio = só aceita ponta embutida.
[[nodiscard]] bool ParseKppPreset(const QByteArray& file_bytes, const KppTipLookup& lookup, ImportedTip& out,
                                  QString& error);

} // namespace Draw
