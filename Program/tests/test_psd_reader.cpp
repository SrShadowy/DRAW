#include "../src/io/file_manager.hpp"
#include "../src/io/psd_reader.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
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


// Documento 4x4 RGB com uma camada de cor sólida, configurável para os casos das correções de
// 2026-12-14: camada passando da borda, 16 bits no bloco "Lr16", modo de mesclagem e seção de
// camadas truncada. A imagem achatada é cinza (77) para reconhecer quando ela é que abriu.
struct SingleLayerPsd {
    uint16_t depth = 8;
    bool in_lr16 = false;        // 16 bits: camadas no bloco adicional "Lr16" (bloco normal vazio)
    int32_t top = 0, left = 0, bottom = 2, right = 2;
    const char* blend_key = "norm";
    uint8_t opacity = 255;
    int fill_opacity = -1;       // >= 0: grava o bloco "iOpa" (opacidade de preenchimento)
    uint8_t r = 200, g = 100, b = 50;
    std::vector<int16_t> broken;           // canais com dados ilegíveis (ZIP inválido)
    const char* block_key = nullptr;       // bloco adicional extra na camada
    std::string block_data;
    bool truncate_second_record = false;   // anuncia 2 camadas e corta o 2º registro
};

constexpr uint8_t kMergedGrey = 77;

std::vector<uint8_t> SolidRawChannel(uint16_t depth, int32_t w, int32_t h, uint8_t value) {
    std::vector<uint8_t> out;
    PushU16(out, 0);
    for (int32_t i = 0; i < w * h; ++i) {
        if (depth == 16) {
            PushU16(out, static_cast<uint16_t>(value * 257));
        } else {
            PushU8(out, value);
        }
    }
    return out;
}

std::vector<uint8_t> BuildSingleLayerPsd(const SingleLayerPsd& o) {
    constexpr uint32_t kSide = 4;
    std::vector<uint8_t> psd;
    PushTag(psd, "8BPS");
    PushU16(psd, 1);
    for (int i = 0; i < 6; ++i) PushU8(psd, 0);
    PushU16(psd, 3);
    PushU32(psd, kSide);
    PushU32(psd, kSide);
    PushU16(psd, o.depth);
    PushU16(psd, 3);
    PushU32(psd, 0);   // color mode data
    PushU32(psd, 0);   // image resources

    const int32_t w = o.right - o.left;
    const int32_t h = o.bottom - o.top;
    const auto channel = [&](int16_t id, uint8_t value) {
        const bool broken = std::find(o.broken.begin(), o.broken.end(), id) != o.broken.end();
        return broken ? std::vector<uint8_t>{0, 2, 9, 9, 9, 9} : SolidRawChannel(o.depth, w, h, value);
    };
    const auto ch_a = channel(-1, 255);
    const auto ch_r = channel(0, o.r);
    const auto ch_g = channel(1, o.g);
    const auto ch_b = channel(2, o.b);
    auto extra = BuildLayerExtra("Solid", "", 99u, false);
    if (o.fill_opacity >= 0) {
        PushTag(extra, "8BIM");
        PushTag(extra, "iOpa");
        PushU32(extra, 4);
        PushU8(extra, static_cast<uint8_t>(o.fill_opacity));
        PushU8(extra, 0); PushU16(extra, 0);   // o resto do bloco de 4 bytes
    }

    if (o.block_key) {
        PushTag(extra, "8BIM");
        PushTag(extra, o.block_key);
        PushU32(extra, static_cast<uint32_t>(o.block_data.size()));
        extra.insert(extra.end(), o.block_data.begin(), o.block_data.end());
        while (extra.size() % 4 != 0) PushU8(extra, 0);
    }

    std::vector<uint8_t> info;
    PushU16(info, o.truncate_second_record ? 2 : 1);
    AppendLayerRecord(info, o.top, o.left, o.bottom, o.right,
                      {{-1, static_cast<uint32_t>(ch_a.size())},
                       {0, static_cast<uint32_t>(ch_r.size())},
                       {1, static_cast<uint32_t>(ch_g.size())},
                       {2, static_cast<uint32_t>(ch_b.size())}},
                      o.blend_key, o.opacity, 0, 0, extra);
    if (o.truncate_second_record) {
        PushU32(info, 0);
        PushU32(info, 0);   // o registro para no meio do retângulo
    } else {
        for (const auto* ch : {&ch_a, &ch_r, &ch_g, &ch_b}) {
            info.insert(info.end(), ch->begin(), ch->end());
        }
    }

    std::vector<uint8_t> lm;
    if (o.in_lr16) {
        PushU32(lm, 0);   // layer info vazio
        PushU32(lm, 0);   // máscara global vazia
        while (info.size() % 4 != 0) PushU8(info, 0);
        PushTag(lm, "8BIM");
        PushTag(lm, "Lr16");
        PushU32(lm, static_cast<uint32_t>(info.size()));
        lm.insert(lm.end(), info.begin(), info.end());
    } else {
        PushU32(lm, static_cast<uint32_t>(info.size()));
        lm.insert(lm.end(), info.begin(), info.end());
    }
    PushU32(psd, static_cast<uint32_t>(lm.size()));
    psd.insert(psd.end(), lm.begin(), lm.end());

    PushU16(psd, 0);   // imagem achatada sem compressão, 3 canais cinza
    const size_t sample_bytes = (o.depth == 16) ? 2u : 1u;
    psd.insert(psd.end(), 3u * kSide * kSide * sample_bytes, kMergedGrey);
    return psd;
}

Canvas LoadPsdBytes(const std::vector<uint8_t>& bytes, const char* file_name, DrawLoadReport* report = nullptr) {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / file_name;
    WriteBytesFile(path, bytes);
    Canvas canvas;
    const Status status = PsdReader::LoadFromFile(path.string(), canvas, report);
    assert(status == Status::Success);
    std::filesystem::remove(path);
    return canvas;
}

bool SameRgb(Color32 c, uint8_t r, uint8_t g, uint8_t b) {
    return c.r == r && c.g == g && c.b == b && c.a == 255;
}

// A camada passa da borda dos dois lados: dentro do canvas os pixels entram, fora não vira ladrilho.
void TestLayerOutsideCanvasIsClipped() {
    SingleLayerPsd o;
    o.top = -1;
    o.left = -300;   // começa um ladrilho inteiro à esquerda do canvas
    o.bottom = 2;
    o.right = 6;
    const Canvas canvas = LoadPsdBytes(BuildSingleLayerPsd(o), "draw_test_psd_clip.psd");
    assert(canvas.LayerCount() == 1);
    const Layer* layer = canvas.GetLayer(0);
    assert(SameRgb(layer->Grid().GetPixel(0, 0), 200, 100, 50));
    assert(SameRgb(layer->Grid().GetPixel(3, 1), 200, 100, 50));
    assert(layer->Grid().GetPixel(0, 2).a == 0);
    for (const auto& [key, tile] : layer->Grid().Tiles()) {
        assert(SparseGrid::KeyToTileX(key) == 0 && SparseGrid::KeyToTileY(key) == 0);
    }
}

// 16 bits: o Photoshop grava as camadas no bloco "Lr16"; antes só a imagem achatada abria.
void TestSixteenBitLayersFromLr16() {
    SingleLayerPsd o;
    o.depth = 16;
    o.in_lr16 = true;
    o.r = 10;
    o.g = 220;
    o.b = 130;
    const Canvas canvas = LoadPsdBytes(BuildSingleLayerPsd(o), "draw_test_psd_lr16.psd");
    assert(canvas.LayerCount() == 1);
    assert(canvas.GetLayer(0)->Name() == "Solid");
    assert(SameRgb(canvas.GetLayer(0)->Grid().GetPixel(1, 1), 10, 220, 130));
}

// "lddg" (Subexposição linear) é a Adição do DRAW; "lum " (Luminosidade) não tem par e abre Normal.
void TestBlendKeysLinearDodgeAndLuminosity() {
    SingleLayerPsd add;
    add.blend_key = "lddg";
    assert(LoadPsdBytes(BuildSingleLayerPsd(add), "draw_test_psd_lddg.psd").GetLayer(0)->Mode()
           == BlendMode::Luminosity);
    SingleLayerPsd lumi;
    lumi.blend_key = "lum ";
    assert(LoadPsdBytes(BuildSingleLayerPsd(lumi), "draw_test_psd_lumi.psd").GetLayer(0)->Mode()
           == BlendMode::Normal);
    SingleLayerPsd hue;
    hue.blend_key = "hue ";
    assert(LoadPsdBytes(BuildSingleLayerPsd(hue), "draw_test_psd_hue.psd").GetLayer(0)->Mode()
           == BlendMode::Hue);
}

// O "Shade/Shine" do SAI sai como Luz linear ("lLit"), com a opacidade no bloco "iOpa" e a do
// registro em 100%. A opacidade da camada no DRAW é o produto das duas.
void TestLinearLightWithFillOpacity() {
    SingleLayerPsd o;
    o.blend_key = "lLit";
    o.opacity = 128;
    o.fill_opacity = 102;
    const Canvas canvas = LoadPsdBytes(BuildSingleLayerPsd(o), "draw_test_psd_llit.psd");
    const Layer* layer = canvas.GetLayer(0);
    assert(layer->Mode() == BlendMode::LinearLight);
    const float expected = (128.0f / 255.0f) * (102.0f / 255.0f);
    assert(std::abs(layer->Opacity() - expected) < 1e-4f);

    SingleLayerPsd plain;   // sem "iOpa": só a do registro
    plain.opacity = 51;
    const Canvas plain_canvas = LoadPsdBytes(BuildSingleLayerPsd(plain), "draw_test_psd_opac.psd");
    assert(std::abs(plain_canvas.GetLayer(0)->Opacity() - 51.0f / 255.0f) < 1e-4f);
}

// Seção de camadas corrompida no meio: em vez de abrir camadas pela metade, abre a imagem achatada.
void TestCorruptedLayerSectionOpensMergedImage() {
    SingleLayerPsd o;
    o.truncate_second_record = true;
    const Canvas canvas = LoadPsdBytes(BuildSingleLayerPsd(o), "draw_test_psd_cut.psd");
    assert(canvas.LayerCount() == 1);
    assert(canvas.GetLayer(0)->Name() == "Camada 1");
    assert(SameRgb(canvas.GetLayer(0)->Grid().GetPixel(1, 1), kMergedGrey, kMergedGrey, kMergedGrey));
}

// O que não dá para ler, e o que o DRAW não faz, é avisado com o nome da camada.
void TestReportsWhatIsMissing() {
    using Lines = std::vector<std::string>;
    const auto load = [](const SingleLayerPsd& o, DrawLoadReport& report) {
        return LoadPsdBytes(BuildSingleLayerPsd(o), "draw_test_psd_report.psd", &report);
    };
    DrawLoadReport clean;
    load({}, clean);
    assert(clean.damaged_items.empty() && clean.unsupported_items.empty());

    SingleLayerPsd all;
    all.broken = {0, 1, 2};
    DrawLoadReport r_all;
    const Canvas empty = load(all, r_all);
    assert((r_all.damaged_items == Lines{"Solid (pixels)"}));
    assert(empty.GetLayer(0)->Grid().ActiveTileCount() == 0);   // antes: um retângulo preto opaco

    SingleLayerPsd one;
    one.broken = {1};
    DrawLoadReport r_one;
    const Canvas partial = load(one, r_one);
    assert((r_one.damaged_items == Lines{"Solid (parte das cores)"}));
    assert(SameRgb(partial.GetLayer(0)->Grid().GetPixel(0, 0), 200, 0, 50));

    SingleLayerPsd alpha;
    alpha.broken = {-1};
    DrawLoadReport r_alpha;
    load(alpha, r_alpha);
    assert((r_alpha.damaged_items == Lines{"Solid (transparência)"}));

    SingleLayerPsd cut;
    cut.truncate_second_record = true;
    DrawLoadReport r_cut;
    load(cut, r_cut);
    assert(r_cut.damaged_items.size() == 1);

    using namespace std::string_literals;
    const auto feature = [&](const char* key, const std::string& data) {
        SingleLayerPsd o;
        o.block_key = key;
        o.block_data = data;
        DrawLoadReport report;
        load(o, report);
        assert(report.damaged_items.empty());
        return report.unsupported_items;
    };
    assert((feature("levl", "x") == Lines{"Solid (camada de ajuste)"}));
    assert((feature("SoCo", "x") == Lines{"Solid (camada de preenchimento)"}));
    assert((feature("lfx2", "masterFXSwitchbool\1 enabbool\1"s) == Lines{"Solid (efeitos de camada)"}));
    assert(feature("lfx2", "masterFXSwitchbool\0 enabbool\1"s).empty());   // olho dos efeitos fechado
    assert(feature("lfx2", "masterFXSwitchbool\1 enabbool\0"s).empty());
}

// Modo que o DRAW não tem abre como Normal e pasta com mesclagem própria mistura diferente: os dois
// avisam. O modo da pasta vem do bloco "lsct"; "pass" (passar através) é como o DRAW já mistura.
void TestReportsBlendDifferences() {
    using namespace std::string_literals;
    using Lines = std::vector<std::string>;
    Canvas opened;
    const auto changed = [&opened](const SingleLayerPsd& o) {
        DrawLoadReport report;
        opened = LoadPsdBytes(BuildSingleLayerPsd(o), "draw_test_psd_blend.psd", &report);
        assert(report.unsupported_items.empty() && report.damaged_items.empty());
        return report.changed_items;
    };
    SingleLayerPsd layer;
    assert(changed(layer).empty());
    layer.blend_key = "pLit";
    assert((changed(layer) == Lines{"Solid (modo Luz do pino, abriu como Normal)"}));

    SingleLayerPsd folder;
    folder.block_key = "lsct";
    folder.block_data = "\0\0\0\1" "8BIMpass"s;
    assert(changed(folder).empty() && !opened.GetLayer(0)->IsolatesContent());
    folder.block_data = "\0\0\0\1" "8BIMnorm"s;
    assert(changed(folder).empty() && opened.GetLayer(0)->IsolatesContent());
    folder.block_data = "\0\0\0\1" "8BIMmul "s;
    assert(changed(folder).empty() && opened.GetLayer(0)->Mode() == BlendMode::Multiply);
    folder.block_data = "\0\0\0\1" "8BIMpLit"s;
    assert((changed(folder) == Lines{"Solid (modo Luz do pino, abriu como Normal)"}));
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

    TestLayerOutsideCanvasIsClipped();
    TestSixteenBitLayersFromLr16();
    TestBlendKeysLinearDodgeAndLuminosity();
    TestCorruptedLayerSectionOpensMergedImage();
    TestLinearLightWithFillOpacity();
    TestReportsWhatIsMissing();
    TestReportsBlendDifferences();
    return 0;
}
