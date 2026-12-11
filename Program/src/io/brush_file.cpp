#include "brush_file.hpp"
#include "atomic_file.hpp"
#include "chunk_tags.hpp"
#include "../brush/brush_preset_json.hpp"
#include "../brush/brush_tip.hpp"

#include <zlib.h>
#include <cstring>
#include <fstream>
#include <utility>
#include <vector>

namespace Draw {

namespace {

constexpr uint32_t kTipChunk = MakeFourCC('T', 'I', 'P', '0');
constexpr uint32_t kFrameChunk = MakeFourCC('F', 'R', 'A', 'M');
constexpr uint32_t kTextureChunk = MakeFourCC('T', 'E', 'X', '0');
constexpr uint32_t kMetaChunk = MakeFourCC('M', 'E', 'T', 'A');

constexpr int kZlibCompressionLevel = 6;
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

bool AppendMaskChunk(std::vector<uint8_t>& out, uint32_t tag, const BrushTip& tip) {
    const int width = tip.Width();
    const int height = tip.Height();
    if (width <= 0 || height <= 0) {
        return true;   // sem máscara: nada a gravar
    }
    if (width > kBrushFileMaxMaskSide || height > kBrushFileMaxMaskSide) {
        return false;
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
                                reinterpret_cast<const Bytef*>(tip.Mask().data()), raw_bytes,
                                kZlibCompressionLevel);
    if (z_res != Z_OK) {
        return false;
    }
    payload.resize(kMaskHeaderBytes + comp_len);
    AppendChunk(out, tag, payload);
    return true;
}

// Payload do chunk -> máscara. Nulo = chunk corrompido (o arquivo inteiro é recusado).
std::shared_ptr<BrushTip> ReadMaskChunk(const std::vector<uint8_t>& payload) {
    if (payload.size() <= kMaskHeaderBytes) {
        return nullptr;
    }
    const uint32_t width = ReadU32(payload.data());
    const uint32_t height = ReadU32(payload.data() + 4);
    if (width == 0 || height == 0 || width > kBrushFileMaxMaskSide || height > kBrushFileMaxMaskSide) {
        return nullptr;
    }
    const std::size_t raw = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<uint8_t> mask(raw);
    uLongf out_len = static_cast<uLongf>(raw);
    const int z_res = uncompress(mask.data(), &out_len, payload.data() + kMaskHeaderBytes,
                                 static_cast<uLong>(payload.size() - kMaskHeaderBytes));
    if (z_res != Z_OK || out_len != raw) {
        return nullptr;
    }
    return BrushTip::FromMask(static_cast<int>(width), static_cast<int>(height), std::move(mask));
}

} // namespace

bool BrushFileBytes(const BrushPreset& preset, std::vector<uint8_t>& out_bytes) {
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
    bool ok = true;
    if (copy.params.custom_tip) {
        ok = AppendMaskChunk(bytes, kTipChunk, *copy.params.custom_tip);
    }
    for (std::size_t i = 0; ok && i < copy.params.tip_frames.size() && i < kBrushFileMaxFrames; ++i) {
        if (copy.params.tip_frames[i]) {
            ok = AppendMaskChunk(bytes, kFrameChunk, *copy.params.tip_frames[i]);
        }
    }
    if (ok && copy.params.texture) {
        ok = AppendMaskChunk(bytes, kTextureChunk, *copy.params.texture);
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

bool LoadBrushFile(const std::string& file_path, BrushPreset& out_preset) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    char magic[sizeof(kBrushFileMagic)]{};
    if (!in.read(magic, sizeof(magic)) || std::memcmp(magic, kBrushFileMagic, sizeof(magic)) != 0) {
        return false;
    }
    uint8_t version_bytes[4]{};
    if (!in.read(reinterpret_cast<char*>(version_bytes), sizeof(version_bytes))) {
        return false;
    }
    if (ReadU32(version_bytes) != kBrushFileVersion) {
        return false;
    }

    bool has_meta = false;
    std::string meta;
    std::shared_ptr<BrushTip> tip;
    std::shared_ptr<BrushTip> texture;
    std::vector<std::shared_ptr<BrushTip>> frames;

    while (in.peek() != std::char_traits<char>::eof()) {
        uint8_t header[kChunkHeaderBytes]{};
        if (!in.read(reinterpret_cast<char*>(header), sizeof(header))) {
            return false;
        }
        const uint32_t tag = ReadU32(header);
        const uint32_t size = ReadU32(header + 4);
        if (size > kMaxChunkBytes) {
            return false;
        }
        std::vector<uint8_t> payload(size);
        if (size > 0 && !in.read(reinterpret_cast<char*>(payload.data()), static_cast<std::streamsize>(size))) {
            return false;
        }

        if (tag == kMetaChunk) {
            meta.assign(payload.begin(), payload.end());
            has_meta = true;
        } else if (tag == kTipChunk || tag == kFrameChunk || tag == kTextureChunk) {
            std::shared_ptr<BrushTip> mask = ReadMaskChunk(payload);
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
