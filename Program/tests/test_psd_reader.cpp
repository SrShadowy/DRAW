#include "../src/io/file_manager.hpp"
#include "../src/io/psd_reader.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

void PushU8(std::vector<uint8_t>& b, uint8_t v) { b.push_back(v); }
void PushU16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v >> 8));
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
}
void PushU32(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
}
void PushTag(std::vector<uint8_t>& b, const char* t) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(t[i]));
}

void WriteBytesFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::vector<uint8_t> BuildRawChannel(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out;
    PushU16(out, 0); // Raw compression
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

std::vector<uint8_t> BuildRleChannel2x2(uint8_t r0a, uint8_t r0b, uint8_t r1a, uint8_t r1b) {
    std::vector<uint8_t> out;
    PushU16(out, 1); // PackBits RLE
    PushU16(out, 3); // row 0 compressed len
    PushU16(out, 3); // row 1 compressed len
    PushU8(out, 1); PushU8(out, r0a); PushU8(out, r0b); // literal 2 bytes
    PushU8(out, 1); PushU8(out, r1a); PushU8(out, r1b); // literal 2 bytes
    return out;
}

std::vector<uint8_t> BuildLayerExtra(const std::string& pascal_name,
                                     const std::string& luni_ascii,
                                     uint32_t lsct_type,
                                     bool has_mask) {
    std::vector<uint8_t> extra;
    if (has_mask) {
        PushU32(extra, 20);
        PushU32(extra, 0); PushU32(extra, 0); PushU32(extra, 2); PushU32(extra, 2);
        PushU8(extra, 255); // default color: visible outside
        PushU8(extra, 0);   // flags
        PushU16(extra, 0);  // padding
    } else {
        PushU32(extra, 0); // no mask
    }
    PushU32(extra, 0); // blending ranges

    PushU8(extra, static_cast<uint8_t>(pascal_name.size()));
    extra.insert(extra.end(), pascal_name.begin(), pascal_name.end());
    const size_t name_total = 1u + pascal_name.size();
    const size_t pad = (4u - (name_total % 4u)) % 4u;
    for (size_t i = 0; i < pad; ++i) PushU8(extra, 0);

    if (!luni_ascii.empty()) {
        PushTag(extra, "8BIM");
        PushTag(extra, "luni");
        const uint32_t luni_len = 4u + static_cast<uint32_t>(luni_ascii.size()) * 2u;
        PushU32(extra, luni_len);
        PushU32(extra, static_cast<uint32_t>(luni_ascii.size()));
        for (unsigned char c : luni_ascii) {
            PushU16(extra, c);
        }
        const size_t lpad = (4u - (luni_len % 4u)) % 4u;
        for (size_t i = 0; i < lpad; ++i) PushU8(extra, 0);
    }

    if (lsct_type != 99u) {
        PushTag(extra, "8BIM");
        PushTag(extra, "lsct");
        PushU32(extra, 4);
        PushU32(extra, lsct_type);
    }
    return extra;
}

void AppendLayerRecord(std::vector<uint8_t>& out,
                       int32_t top, int32_t left, int32_t bottom, int32_t right,
                       const std::vector<std::pair<int16_t, uint32_t>>& ch_refs,
                       const char* blend_key,
                       uint8_t opacity,
                       uint8_t clipping,
                       uint8_t flags,
                       const std::vector<uint8_t>& extra) {
    PushU32(out, static_cast<uint32_t>(top));
    PushU32(out, static_cast<uint32_t>(left));
    PushU32(out, static_cast<uint32_t>(bottom));
    PushU32(out, static_cast<uint32_t>(right));
    PushU16(out, static_cast<uint16_t>(ch_refs.size()));
    for (const auto& [cid, clen] : ch_refs) {
        PushU16(out, static_cast<uint16_t>(cid));
        PushU32(out, clen);
    }
    PushTag(out, "8BIM");
    PushTag(out, blend_key);
    PushU8(out, opacity);
    PushU8(out, clipping);
    PushU8(out, flags);
    PushU8(out, 0);
    PushU32(out, static_cast<uint32_t>(extra.size()));
    out.insert(out.end(), extra.begin(), extra.end());
}

std::vector<uint8_t> BuildTestPsdWithLayers() {
    std::vector<uint8_t> psd;
    // Header: 4x4 RGB 8-bit
    PushTag(psd, "8BPS");
    PushU16(psd, 1);
    for (int i = 0; i < 6; ++i) PushU8(psd, 0);
    PushU16(psd, 4);
    PushU32(psd, 4);
    PushU32(psd, 4);
    PushU16(psd, 8);
    PushU16(psd, 3); // RGB

    PushU32(psd, 0); // Color mode data

    // Image resources: 0x03ED resolution = 150 DPI
    std::vector<uint8_t> res;
    PushTag(res, "8BIM");
    PushU16(res, 0x03ED);
    PushU16(res, 0); // empty pascal name + pad
    PushU32(res, 16);
    PushU32(res, 150u << 16);
    PushU16(res, 1); PushU16(res, 1);
    PushU32(res, 150u << 16);
    PushU16(res, 1); PushU16(res, 1);
    PushU32(psd, static_cast<uint32_t>(res.size()));
    psd.insert(psd.end(), res.begin(), res.end());

    // Layer 0 (bottom): </Layer group> divider
    const auto extra_div = BuildLayerExtra("</Layer group>", "", 3, false);
    const std::vector<uint8_t> empty_ch = {0, 0};

    // Layer 1 (inside folder): 2x2 at (1, 1) with RLE channels and mask
    const auto ch_r = BuildRleChannel2x2(200, 10, 20, 30);
    const auto ch_g = BuildRleChannel2x2(100, 40, 50, 60);
    const auto ch_b = BuildRleChannel2x2(50, 70, 80, 90);
    const auto ch_a = BuildRleChannel2x2(255, 128, 255, 0);
    const auto ch_m = BuildRawChannel({255, 55, 0, 200});
    const auto extra_paint = BuildLayerExtra("Paint", "Pintura", 99u, true);

    // Layer 2 (top of folder): open folder
    const auto extra_folder = BuildLayerExtra("Group", "Grupo", 1, false);

    std::vector<uint8_t> layer_info;
    PushU16(layer_info, 3); // 3 layer records
    AppendLayerRecord(layer_info, 0, 0, 0, 0,
                      {{-1, 2}, {0, 2}, {1, 2}, {2, 2}}, "norm", 255, 0, 0x02, extra_div);
    AppendLayerRecord(layer_info, 1, 1, 3, 3,
                      {{-2, static_cast<uint32_t>(ch_m.size())},
                       {-1, static_cast<uint32_t>(ch_a.size())},
                       {0, static_cast<uint32_t>(ch_r.size())},
                       {1, static_cast<uint32_t>(ch_g.size())},
                       {2, static_cast<uint32_t>(ch_b.size())}},
                      "mul ", 128, 1, 0x01, extra_paint);
    AppendLayerRecord(layer_info, 0, 0, 0, 0,
                      {{-1, 2}, {0, 2}, {1, 2}, {2, 2}}, "norm", 255, 0, 0x00, extra_folder);

    // Channel image data in record order
    for (int i = 0; i < 4; ++i) layer_info.insert(layer_info.end(), empty_ch.begin(), empty_ch.end());
    layer_info.insert(layer_info.end(), ch_m.begin(), ch_m.end());
    layer_info.insert(layer_info.end(), ch_a.begin(), ch_a.end());
    layer_info.insert(layer_info.end(), ch_r.begin(), ch_r.end());
    layer_info.insert(layer_info.end(), ch_g.begin(), ch_g.end());
    layer_info.insert(layer_info.end(), ch_b.begin(), ch_b.end());
    for (int i = 0; i < 4; ++i) layer_info.insert(layer_info.end(), empty_ch.begin(), empty_ch.end());

    std::vector<uint8_t> lm;
    PushU32(lm, static_cast<uint32_t>(layer_info.size()));
    lm.insert(lm.end(), layer_info.begin(), layer_info.end());
    PushU32(psd, static_cast<uint32_t>(lm.size()));
    psd.insert(psd.end(), lm.begin(), lm.end());

    // Merged image (raw dummy)
    PushU16(psd, 0);
    psd.resize(psd.size() + 4u * 4u * 4u, 0);
    return psd;
}

} // namespace

int main(int, char**) {
    const std::filesystem::path tmp_dir = std::filesystem::temp_directory_path();
    const std::filesystem::path psd_path = tmp_dir / "draw_test_layers.psd";
    WriteBytesFile(psd_path, BuildTestPsdWithLayers());

    Canvas canvas;
    FileManager fm;
    assert(fm.OpenDocument(psd_path.string(), canvas) == Status::Success);
    assert(canvas.Width() == 4);
    assert(canvas.Height() == 4);
    assert(canvas.DPI() == 150.0);
    assert(canvas.LayerCount() == 2); // paint layer + folder (divider omitted)

    const Layer* paint = canvas.GetLayer(0);
    const Layer* folder = canvas.GetLayer(1);
    assert(paint && folder);
    assert(folder->Type() == LayerType::Folder);
    assert(folder->Name() == "Grupo");
    assert(paint->ParentFolderId() == folder->Id());
    assert(paint->Name() == "Pintura");
    assert(paint->Mode() == BlendMode::Multiply);
    assert(paint->IsClippingGroup());
    assert(paint->IsLockTransparency());
    assert(paint->HasMask());

    const Color32 p11 = paint->Grid().GetPixel(1, 1);
    assert(p11.r == 200 && p11.g == 100 && p11.b == 50 && p11.a == 255);
    const Color32 p22 = paint->Grid().GetPixel(2, 2);
    assert(p22.a == 0);

    // PSD mask (255, 55, 0, 200) -> DRAW hide alpha (0, 200, 255, 55)
    assert(paint->MaskGrid().GetPixel(0, 0).a == 0);
    assert(paint->MaskGrid().GetPixel(1, 0).a == 200);
    assert(paint->MaskGrid().GetPixel(0, 1).a == 255);
    assert(paint->MaskGrid().GetPixel(1, 1).a == 55);

    std::filesystem::remove(psd_path);

    // Corrupted PSD should fail cleanly
    const std::filesystem::path bad_path = tmp_dir / "draw_test_bad.psd";
    WriteBytesFile(bad_path, {'8', 'B', 'P', 'S', 0, 1});
    assert(PsdReader::LoadFromFile(bad_path.string(), canvas) != Status::Success);
    std::filesystem::remove(bad_path);

    return 0;
}
