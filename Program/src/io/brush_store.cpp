#include "brush_store.hpp"
#include "atomic_file.hpp"
#include "brush_file.hpp"
#include "../brush/brush_preset_json.hpp"
#include "../brush/brush_tip.hpp"
#include "../brush/mini_json.hpp"
#include "../core/base/content_hash.hpp"
#include "../core/base/logger.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <unordered_map>

namespace Draw {

namespace fs = std::filesystem;

namespace {

bool EndsWith(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool IsSafeFileNameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

// Nome de arquivo estável a partir do id (só ASCII seguro); repetido ganha sufixo _2, _3...
std::string FileNameForPreset(const BrushPreset& preset, std::set<std::string>& used) {
    std::string stem;
    const std::string& source = preset.id.empty() ? preset.name : preset.id;
    for (char c : source) {
        if (stem.size() >= kBrushFileNameMaxChars) {
            break;
        }
        stem.push_back(IsSafeFileNameChar(c) ? c : '_');
    }
    if (stem.empty()) {
        stem = "brush";
    }
    std::string name = stem + kBrushFileExtension;
    for (int n = 2; used.count(name) > 0; ++n) {
        name = stem + "_" + std::to_string(n) + kBrushFileExtension;
    }
    used.insert(name);
    return name;
}

// Entrada da ordem vem do disco: só nome simples de .drawbrush (sem pasta, sem "..").
bool IsStoreEntryName(const std::string& name) {
    if (name.empty() || name.size() > kBrushStoreEntryMaxChars) {
        return false;
    }
    if (!EndsWith(name, kBrushFileExtension) || name.find("..") != std::string::npos) {
        return false;
    }
    return name.find('/') == std::string::npos && name.find('\\') == std::string::npos;
}

bool ReadWholeFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool WriteOrderFile(const fs::path& store, const std::vector<std::string>& names) {
    std::string json = "[";
    for (std::size_t i = 0; i < names.size(); ++i) {
        json += i == 0 ? "\n  " : ",\n  ";
        MiniJson::AppendEscapedJsonString(json, names[i]);
    }
    json += "\n]\n";
    AtomicFileWriter writer((store / kBrushStoreOrderFile).string());
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!writer.Stream().good()) {
        writer.Abort();
        return false;
    }
    return IsOk(writer.Commit());
}

std::vector<std::string> ReadOrderFile(const fs::path& store) {
    std::vector<std::string> names;
    std::ifstream in(store / kBrushStoreOrderFile, std::ios::binary);
    if (!in.is_open()) {
        return names;
    }
    const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    MiniJson::JsonValue root;
    if (!MiniJson::ParseJson(content, root)) {
        LOG_WARN("BrushStore", "Ordem da paleta ilegível; os pincéis vêm por nome");
        return names;
    }
    const auto* arr = std::get_if<MiniJson::JsonArray>(&root.data);
    if (!arr) {
        return names;
    }
    for (const MiniJson::JsonValue& item : *arr) {
        const auto* name = std::get_if<std::string>(&item.data);
        if (name && IsStoreEntryName(*name) && std::find(names.begin(), names.end(), *name) == names.end()) {
            names.push_back(*name);
        }
    }
    return names;
}

constexpr std::size_t kMaxCachedBrushStamps = 2048;

void HashTip(uint64_t& h, const std::shared_ptr<BrushTip>& tip) noexcept {
    if (!tip) {
        const uint8_t absent = 0;
        HashContent(h, &absent, 1);
        return;
    }
    const int dims[2] = {tip->Width(), tip->Height()};
    HashContent(h, dims, sizeof(dims));
    if (const uint64_t key = tip->ContentKey(); key != 0) {
        HashContent(h, &key, sizeof(key));   // sem abrir a máscara
        return;
    }
    const auto& mask = tip->Mask();
    if (!mask.empty()) {
        HashContent(h, mask.data(), mask.size());
    }
}

uint64_t ComputePresetContentHash(const BrushPreset& preset) {
    BrushPreset copy = preset;
    copy.is_builtin = false;
    copy.tip_image_path.clear();
    copy.tip_frame_paths.clear();
    copy.texture_path.clear();

    const std::string meta = BrushPresetsJson({copy});
    uint64_t h = kContentHashStart;
    HashContent(h, meta.data(), meta.size());
    // F34b: a imagem do ícone não vai no META, mas mudá-la precisa regravar o `.drawbrush`.
    HashContent(h, copy.icon_image.data(), copy.icon_image.size());
    HashTip(h, copy.params.custom_tip);
    const std::size_t frame_count = std::min<std::size_t>(copy.params.tip_frames.size(), kBrushFileMaxFrames);
    HashContent(h, &frame_count, sizeof(frame_count));
    for (std::size_t i = 0; i < frame_count; ++i) {
        HashTip(h, copy.params.tip_frames[i]);
    }
    HashTip(h, copy.params.texture);
    return h;
}

struct CachedBrushStamp {
    uint64_t content_hash = 0;
    std::uintmax_t file_size = 0;
    fs::file_time_type mtime{};
};

struct BrushStampCache {
    std::mutex mutex;
    std::unordered_map<std::string, CachedBrushStamp> entries;
};

BrushStampCache& GlobalBrushStampCache() {
    static BrushStampCache cache;
    return cache;
}

bool MatchesCachedBrushStamp(const fs::path& path, uint64_t content_hash) {
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec) {
        return false;
    }
    const fs::file_time_type mtime = fs::last_write_time(path, ec);
    if (ec) {
        return false;
    }
    BrushStampCache& cache = GlobalBrushStampCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    const auto it = cache.entries.find(path.string());
    return it != cache.entries.end() && it->second.content_hash == content_hash &&
           it->second.file_size == size && it->second.mtime == mtime;
}

void UpdateCachedBrushStamp(const fs::path& path, uint64_t content_hash) {
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec) {
        return;
    }
    const fs::file_time_type mtime = fs::last_write_time(path, ec);
    if (ec) {
        return;
    }
    BrushStampCache& cache = GlobalBrushStampCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    if (cache.entries.size() >= kMaxCachedBrushStamps) {
        cache.entries.clear();
    }
    cache.entries[path.string()] = CachedBrushStamp{content_hash, size, mtime};
}

// Grava o pincel se os bytes mudaram. Devolve false se falhou.
bool SaveOneBrush(const fs::path& path, const BrushPreset& preset, BrushStoreReport& report) {
    const uint64_t content_hash = ComputePresetContentHash(preset);
    if (MatchesCachedBrushStamp(path, content_hash)) {
        ++report.unchanged;
        return true;
    }
    std::vector<uint8_t> bytes;
    if (!BrushFileBytes(preset, bytes)) {
        return false;
    }
    std::vector<uint8_t> current;
    if (ReadWholeFile(path, current) && current == bytes) {
        UpdateCachedBrushStamp(path, content_hash);
        ++report.unchanged;
        return true;
    }
    if (!WriteBrushFileBytes(path.string(), bytes)) {
        return false;
    }
    UpdateCachedBrushStamp(path, content_hash);
    ++report.written;
    return true;
}

void RemoveDroppedBrushes(const fs::path& store, const std::set<std::string>& keep, BrushStoreReport& report) {
    std::error_code ec;
    std::vector<fs::path> dropped;
    for (const fs::directory_entry& entry : fs::directory_iterator(store, ec)) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file(ec) && EndsWith(name, kBrushFileExtension) && keep.count(name) == 0) {
            dropped.push_back(entry.path());
        }
    }
    for (const fs::path& path : dropped) {
        fs::remove(path, ec);
        fs::remove(path.string() + kBrushBackupSuffix, ec);
        ++report.removed;
    }
}

// Lê um pincel, sem abrir as máscaras (só quando ele for usado ou desenhado); ilegível -> tenta o .bak; sem cura -> renomeia para .corrupt.
bool LoadOneBrush(const fs::path& path, BrushPreset& out) {
    const std::string backup = path.string() + kBrushBackupSuffix;
    if (LoadBrushFile(path.string(), out, {BrushMaskLoading::When::WhenUsed, backup})) {
        // O disco já tem exatamente isto: a primeira gravação não precisa montar o pincel para saber.
        UpdateCachedBrushStamp(path, ComputePresetContentHash(out));
        return true;
    }
    if (LoadBrushFile(backup, out)) {
        LOG_WARN("BrushStore", "Pincel {} ilegível; usado o .bak", path.filename().string());
        return true;
    }
    std::error_code ec;
    fs::rename(path, path.string() + kBrushCorruptSuffix, ec);
    LOG_WARN("BrushStore", "Pincel {} ilegível; guardado como {}", path.filename().string(), kBrushCorruptSuffix);
    return false;
}

std::vector<std::string> UnlistedBrushFiles(const fs::path& store, const std::vector<std::string>& listed) {
    std::vector<std::string> extra;
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(store, ec)) {
        const std::string name = entry.path().filename().string();
        const bool listed_already = std::find(listed.begin(), listed.end(), name) != listed.end();
        if (entry.is_regular_file(ec) && IsStoreEntryName(name) && !listed_already) {
            extra.push_back(name);
        }
    }
    std::sort(extra.begin(), extra.end());
    return extra;
}

} // namespace

std::string BrushStoreDirectory(const std::string& config_dir) {
    return (fs::path(config_dir) / kBrushStoreFolder).string();
}

bool SameBrushContent(const BrushPreset& a, const BrushPreset& b) {
    return ComputePresetContentHash(a) == ComputePresetContentHash(b);
}

bool HasBrushStore(const std::string& store_dir) {
    std::error_code ec;
    return fs::exists(fs::path(store_dir) / kBrushStoreOrderFile, ec);
}

bool SaveBrushStore(const std::string& store_dir, const std::vector<BrushPreset>& presets,
                    BrushStoreReport* report) {
    BrushStoreReport local;
    const fs::path store(store_dir);
    std::error_code ec;
    fs::create_directories(store, ec);

    // Ordem dos passos: pincéis, depois a ordem, por último os removidos. Uma queda em qualquer
    // ponto deixa um armazenamento legível (no pior caso um pincel removido volta).
    std::set<std::string> used;
    std::vector<std::string> order;
    bool ok = true;
    for (const BrushPreset& preset : presets) {
        if (preset.is_builtin) {
            continue;
        }
        const std::string name = FileNameForPreset(preset, used);
        if (SaveOneBrush(store / name, preset, local)) {
            order.push_back(name);
        } else {
            ++local.failed;
            ok = false;
            LOG_WARN("BrushStore", "Falha ao gravar o pincel {} ({})", preset.name, name);
        }
    }
    if (!WriteOrderFile(store, order)) {
        ok = false;
    } else if (ok) {
        // Só remove quando tudo foi gravado: falha parcial não apaga o arquivo antigo do pincel.
        RemoveDroppedBrushes(store, used, local);
    }
    if (report) {
        *report = local;
    }
    return ok;
}

void LoadBrushStore(const std::string& store_dir, std::vector<BrushPreset>& out_presets,
                    BrushStoreReport* report) {
    BrushStoreReport local;
    const fs::path store(store_dir);
    std::vector<std::string> names = ReadOrderFile(store);
    const std::vector<std::string> extra = UnlistedBrushFiles(store, names);
    names.insert(names.end(), extra.begin(), extra.end());

    std::error_code ec;
    for (const std::string& name : names) {
        const fs::path path = store / name;
        if (!fs::exists(path, ec)) {
            continue;   // listado, mas apagado por fora: some da paleta
        }
        BrushPreset preset;
        if (LoadOneBrush(path, preset)) {
            out_presets.push_back(std::move(preset));
        } else {
            ++local.skipped;
        }
    }
    if (report) {
        *report = local;
    }
}

BrushStoreMigration MigrateLegacyBrushJson(const std::string& config_dir) {
    const fs::path config(config_dir);
    const fs::path legacy = config / kLegacyBrushJsonFile;
    const std::string store = BrushStoreDirectory(config_dir);
    std::error_code ec;
    if (HasBrushStore(store) || !fs::exists(legacy, ec)) {
        return BrushStoreMigration::NotNeeded;
    }
    std::vector<BrushPreset> presets;
    if (!LoadBrushPresetsJson(legacy.string(), presets)) {
        LOG_WARN("BrushStore", "draw_brushes.json ilegível; migração adiada");
        return BrushStoreMigration::Failed;
    }
    if (!SaveBrushStore(store, presets)) {
        return BrushStoreMigration::Failed;
    }
    // O JSON antigo fica como .bak (nada se perde). Se já houver um .bak, o JSON fica onde está:
    // o armazenamento novo já tem precedência.
    const fs::path backup = legacy.string() + kBrushBackupSuffix;
    if (!fs::exists(backup, ec)) {
        fs::rename(legacy, backup, ec);
    }
    LOG_INFO("BrushStore", "Migrados {} pincéis para {}", presets.size(), store);
    return BrushStoreMigration::Migrated;
}

} // namespace Draw
