#pragma once

#include "../brush/brush_preset.hpp"
#include <string>
#include <vector>

namespace Draw {

// F21i — armazenamento dos pincéis: um .drawbrush por pincel em <config>/brushes, mais um arquivo
// com a ordem da paleta. Cada pincel é gravado de forma atômica e só quando mudou; uma queda no
// meio afeta no máximo um pincel. Os presets embutidos continuam no código; só os que o usuário
// alterou vão para o disco, numa pasta à parte com o mesmo formato (BrushManager::SaveToDisk).
inline constexpr char kBrushStoreFolder[] = "brushes";
inline constexpr char kEditedBuiltinStoreFolder[] = "brushes_builtin";
inline constexpr char kBrushStoreOrderFile[] = "palette_order.json";
inline constexpr char kBrushFileExtension[] = ".drawbrush";
inline constexpr char kLegacyBrushJsonFile[] = "draw_brushes.json";
inline constexpr char kBrushBackupSuffix[] = ".bak";       // o mesmo do AtomicFileWriter
inline constexpr char kBrushCorruptSuffix[] = ".corrupt";  // ilegível: fica guardado, fora da paleta
inline constexpr std::size_t kBrushFileNameMaxChars = 80;     // radical tirado do id
inline constexpr std::size_t kBrushStoreEntryMaxChars = 128;  // nome lido da ordem (radical + _N + extensão)

struct BrushStoreReport {
    int written = 0;     // gravados (novos ou alterados)
    int unchanged = 0;   // iguais ao que já estava no disco
    int removed = 0;     // apagados (pincel removido da paleta)
    int failed = 0;      // não gravados
    int skipped = 0;     // na leitura: ilegíveis, nem pelo .bak
};

[[nodiscard]] std::string BrushStoreDirectory(const std::string& config_dir);
// O armazenamento existe quando o arquivo de ordem existe.
[[nodiscard]] bool HasBrushStore(const std::string& store_dir);

// Grava os presets customizados (is_builtin == false). false = algum pincel ou a ordem falhou.
[[nodiscard]] bool SaveBrushStore(const std::string& store_dir, const std::vector<BrushPreset>& presets,
                                  BrushStoreReport* report = nullptr);

// Anexa os pincéis na ordem da paleta; arquivos fora da ordem vêm depois, por nome. Um arquivo
// ilegível é lido do .bak; sem cura, vira .corrupt (não some na próxima gravação).
void LoadBrushStore(const std::string& store_dir, std::vector<BrushPreset>& out_presets,
                    BrushStoreReport* report = nullptr);

// Mesmo conteúdo gravável (META, ícone e máscaras).
[[nodiscard]] bool SameBrushContent(const BrushPreset& a, const BrushPreset& b);

enum class BrushStoreMigration { NotNeeded, Migrated, Failed };

// 1ª abertura: lê o draw_brushes.json antigo (com os PNGs), grava o armazenamento e renomeia o
// JSON para .bak. Falhou = nada foi renomeado (o JSON continua valendo).
[[nodiscard]] BrushStoreMigration MigrateLegacyBrushJson(const std::string& config_dir);

} // namespace Draw
