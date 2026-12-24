#include "brush_file.hpp"
#include "atomic_file.hpp"
#include "chunk_tags.hpp"
#include "../brush/brush_preset_json.hpp"
#include "../brush/brush_tip.hpp"
#include "../core/base/content_hash.hpp"
#include "../core/base/logger.hpp"

#include <zlib.h>
#include <cstring>
#include <functional>
#include <fstream>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr uint32_t kTipChunk = MakeFourCC('T', 'I', 'P', '0');
constexpr uint32_t kFrameChunk = MakeFourCC('F', 'R', 'A', 'M');
constexpr uint32_t kTextureChunk = MakeFourCC('T', 'E', 'X', '0');
constexpr uint32_t kMetaChunk = MakeFourCC('M', 'E', 'T', 'A');
// F34b: imagem própria do ícone (bytes crus), depois do META.
constexpr uint32_t kIconChunk = MakeFourCC('I', 'C', 'O', 'N');

constexpr uint32_t kChunkHeaderBytes = 8;
constexpr uint32_t kMaskHeaderBytes = 8;   // largura + altura
constexpr std::size_t kMaxChunkBytes = 8u << 20;
constexpr std::size_t kMaxMetaBytes = 4u << 20;

uint32_t ReadU32(const uint8_t* data) noexcept {
    return static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[3]) << 24);
}

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
}

void AppendChunk(std::vector<uint8_t>& out, uint32_t tag, const std::vector<uint8_t>& payload) {
    AppendU32(out, tag);
    AppendU32(out, static_cast<uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
}

bool AppendMaskChunk(std::vector<uint8_t>& out, uint32_t tag, const BrushTip& tip, int zlib_level) {
    const int width = tip.Width();
    const int height = tip.Height();
    if (width <= 0 || height <= 0) {
        return true;   // sem máscara: nada a gravar
    }
    if (width > kBrushFileMaxMaskSide || height > kBrushFileMaxMaskSide) {
        return false;
    }
    const std::vector<uint8_t>& mask = tip.Mask();
    if (tip.FailedToOpen()) {
        return false;   // o arquivo de onde ela veio é melhor que uma máscara vazia
    }
    const uLong raw_bytes = static_cast<uLong>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    const uLong bound_bytes = compressBound(raw_bytes);
    std::vector<uint8_t> payload;
    payload.reserve(kMaskHeaderBytes + bound_bytes);
    AppendU32(payload, static_cast<uint32_t>(width));
    AppendU32(payload, static_cast<uint32_t>(height));
    payload.resize(kMaskHeaderBytes + bound_bytes);

    uLongf comp_len = bound_bytes;
    const int z_res = compress2(payload.data() + kMaskHeaderBytes, &comp_len,
                                reinterpret_cast<const Bytef*>(mask.data()), raw_bytes,
                                zlib_level);
    if (z_res != Z_OK) {
        return false;
    }
    payload.resize(kMaskHeaderBytes + comp_len);
    AppendChunk(out, tag, payload);
    return true;
}

// Os pixels da máscara, ou vazio se a compressão está estragada. O cabeçalho já foi conferido.
std::vector<uint8_t> InflateMask(const std::vector<uint8_t>& payload, std::size_t raw) {
    std::vector<uint8_t> mask(raw);
    uLongf out_len = static_cast<uLongf>(raw);
    const int z_res = uncompress(mask.data(), &out_len, payload.data() + kMaskHeaderBytes,
                                 static_cast<uLong>(payload.size() - kMaskHeaderBytes));
    if (z_res != Z_OK || out_len != raw) {
        return {};
    }
    return mask;
}

// A mesma máscara (a ponta, a textura ou o quadro `frame`) num pincel já lido.
std::shared_ptr<BrushTip> MaskOf(const BrushPreset& preset, uint32_t tag, std::size_t frame) {
    if (tag == kTipChunk) {
        return preset.params.custom_tip;
    }
    if (tag == kTextureChunk) {
        return preset.params.texture;
    }
    return frame < preset.params.tip_frames.size() ? preset.params.tip_frames[frame] : nullptr;
}

std::vector<uint8_t> MaskFromBackup(const std::string& backup_path, uint32_t tag, std::size_t frame) {
    BrushPreset backup;
    if (!backup_path.empty() && LoadBrushFile(backup_path, backup)) {
        if (const std::shared_ptr<BrushTip> mask = MaskOf(backup, tag, frame)) {
            LOG_WARN("BrushFile", "Máscara de pincel ilegível; usada a de {}", backup_path);
            return mask->Mask();
        }
    }
    LOG_WARN("BrushFile", "Máscara de pincel ilegível e sem cópia ({})", backup_path);
    return {};
}

// Payload do chunk -> máscara. Nulo = chunk corrompido (o arquivo inteiro é recusado). `frame` é o
// número do quadro, para achar o mesmo no .bak.
std::shared_ptr<BrushTip> ReadMaskChunk(std::vector<uint8_t> payload, const BrushMaskLoading& masks, uint32_t tag,
                                        std::size_t frame) {
    if (payload.size() <= kMaskHeaderBytes) {
        return nullptr;
    }
    const uint32_t width = ReadU32(payload.data());
    const uint32_t height = ReadU32(payload.data() + 4);
    if (width == 0 || height == 0 || width > kBrushFileMaxMaskSide || height > kBrushFileMaxMaskSide) {
        return nullptr;
    }
    const std::size_t raw = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (masks.when == BrushMaskLoading::When::WhenUsed) {
        uint64_t key = kContentHashStart;
        HashContent(key, payload.data(), payload.size());
        return BrushTip::FromDeferred(
            static_cast<int>(width), static_cast<int>(height), key,
            [payload = std::move(payload), raw, tag, frame, backup = masks.backup_path] {
                std::vector<uint8_t> mask = InflateMask(payload, raw);
                return mask.empty() ? MaskFromBackup(backup, tag, frame) : mask;
            });
    }
    std::vector<uint8_t> mask = InflateMask(payload, raw);
    if (mask.empty()) {
        return nullptr;
    }
    return BrushTip::FromMask(static_cast<int>(width), static_cast<int>(height), std::move(mask));
}

} // namespace

bool BrushFileBytes(const BrushPreset& preset, std::vector<uint8_t>& out_bytes, int mask_zlib_level) {
    BrushPreset copy = preset;
    copy.is_builtin = false;
    copy.tip_image_path.clear();
    copy.tip_frame_paths.clear();
    copy.texture_path.clear();

    const std::string meta = BrushPresetsJson({copy});
    if (meta.size() > kMaxMetaBytes) {
        return false;
    }
    const std::vector<uint8_t> meta_payload(meta.begin(), meta.end());

    std::vector<uint8_t> bytes(kBrushFileMagic, kBrushFileMagic + sizeof(kBrushFileMagic));
    AppendU32(bytes, kBrushFileVersion);
    AppendChunk(bytes, kMetaChunk, meta_payload);
    if (!copy.icon_image.empty()) {
        if (copy.icon_image.size() > kBrushPresetMaxIconBytes) {
            return false;   // imagem acima do teto não vira arquivo de pincel
        }
        AppendChunk(bytes, kIconChunk, copy.icon_image);
    }
    bool ok = true;
    if (copy.params.custom_tip) {
        ok = AppendMaskChunk(bytes, kTipChunk, *copy.params.custom_tip, mask_zlib_level);
    }
    for (std::size_t i = 0; ok && i < copy.params.tip_frames.size() && i < kBrushFileMaxFrames; ++i) {
        if (copy.params.tip_frames[i]) {
            ok = AppendMaskChunk(bytes, kFrameChunk, *copy.params.tip_frames[i], mask_zlib_level);
        }
    }
    if (ok && copy.params.texture) {
        ok = AppendMaskChunk(bytes, kTextureChunk, *copy.params.texture, mask_zlib_level);
    }
    if (!ok) {
        return false;
    }
    out_bytes = std::move(bytes);
    return true;
}

bool WriteBrushFileBytes(const std::string& file_path, const std::vector<uint8_t>& bytes) {
    AtomicFileWriter writer(file_path);
    if (!writer.IsOpen()) {
        return false;
    }
    writer.Stream().write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!writer.Stream().good()) {
        writer.Abort();
        return false;
    }
    return IsOk(writer.Commit());
}

bool SaveBrushFile(const std::string& file_path, const BrushPreset& preset) {
    std::vector<uint8_t> bytes;
    return BrushFileBytes(preset, bytes) && WriteBrushFileBytes(file_path, bytes);
}

bool LoadBrushFile(const std::string& file_path, BrushPreset& out_preset, const BrushMaskLoading& masks) {
    std::ifstream in(file_path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return false;
    }
    const std::streamoff size = in.tellg();
    if (size <= 0 || static_cast<std::size_t>(size) > kBrushFileMaxBytes) {
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return false;
    }
    return ParseBrushFileBytes(bytes.data(), bytes.size(), out_preset, masks);
}

bool ParseBrushFileBytes(const uint8_t* data, std::size_t size, BrushPreset& out_preset,
                         const BrushMaskLoading& masks) {
    constexpr std::size_t kHeaderBytes = sizeof(kBrushFileMagic) + sizeof(uint32_t);
    if (data == nullptr || size < kHeaderBytes ||
        std::memcmp(data, kBrushFileMagic, sizeof(kBrushFileMagic)) != 0) {
        return false;
    }
    if (ReadU32(data + sizeof(kBrushFileMagic)) != kBrushFileVersion) {
        return false;
    }

    bool has_meta = false;
    std::string meta;
    std::vector<uint8_t> icon_image;
    std::shared_ptr<BrushTip> tip;
    std::shared_ptr<BrushTip> texture;
    std::vector<std::shared_ptr<BrushTip>> frames;

    std::size_t pos = kHeaderBytes;
    while (pos < size) {
        if (size - pos < kChunkHeaderBytes) {
            return false;
        }
        const uint32_t tag = ReadU32(data + pos);
        const uint32_t chunk_size = ReadU32(data + pos + 4);
        pos += kChunkHeaderBytes;
        if (chunk_size > kMaxChunkBytes || chunk_size > size - pos) {
            return false;
        }
        std::vector<uint8_t> payload(data + pos, data + pos + chunk_size);
        pos += chunk_size;

        if (tag == kMetaChunk) {
            meta.assign(payload.begin(), payload.end());
            has_meta = true;
        } else if (tag == kIconChunk) {
            if (payload.size() <= kBrushPresetMaxIconBytes) {
                icon_image = payload;   // acima do teto num arquivo não confiável: ignorada
            }
        } else if (tag == kTipChunk || tag == kFrameChunk || tag == kTextureChunk) {
            std::shared_ptr<BrushTip> mask = ReadMaskChunk(std::move(payload), masks, tag, frames.size());
            if (!mask) {
                return false;
            }
            if (tag == kTipChunk) {
                tip = std::move(mask);
            } else if (tag == kTextureChunk) {
                texture = std::move(mask);
            } else if (frames.size() < kBrushFileMaxFrames) {
                frames.push_back(std::move(mask));
            }
        }
        // Chunk desconhecido: pulado (compatibilidade para frente).
    }

    if (!has_meta || meta.size() > kMaxMetaBytes) {
        return false;
    }
    std::vector<BrushPreset> presets;
    if (!ParseBrushPresetsJson(meta, presets) || presets.empty()) {
        return false;
    }

    BrushPreset preset = std::move(presets.front());
    preset.is_builtin = false;
    preset.tip_image_path.clear();
    preset.tip_frame_paths.clear();
    preset.texture_path.clear();
    preset.icon_image = std::move(icon_image);
    preset.params.custom_tip = std::move(tip);
    preset.params.tip_frames = std::move(frames);
    if (!preset.params.custom_tip && !preset.params.tip_frames.empty()) {
        preset.params.custom_tip = preset.params.tip_frames.front();
    }
    preset.params.texture = std::move(texture);
    out_preset = std::move(preset);
    return true;
}

} // namespace Draw
