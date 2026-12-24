// F21c/F21i — arquivo de pincel: lista de controles escondidos no JSON e round-trip do .drawbrush
// (ponta, quadros e textura bit a bit; metadados e parâmetros). Também recusa cabeçalho, versão,
// chunk e máscara inválidos, e ignora um chunk desconhecido.
#include "../src/io/brush_file.hpp"
#include "../src/brush/brush_param_catalog.hpp"
#include "../src/brush/brush_preset_json.hpp"
#include "../src/brush/brush_tip.hpp"
#include "../src/brush/mini_json.hpp"
#include "../src/io/chunk_tags.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace Draw;

namespace {

std::string TempFile(const char* stem, const char* suffix) {
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
    const std::filesystem::path base = ec ? std::filesystem::path("/tmp") : dir;
    std::filesystem::create_directories(base, ec);
    std::random_device random;
    char name[96];
    std::snprintf(name, sizeof(name), "%s_%u%s", stem, random(), suffix);
    return (base / name).string();
}

bool SameParams(const BrushParams& a, const BrushParams& b) {
    for (const BrushParamDesc& desc : BrushParamCatalog()) {
        if (desc.get(a) != desc.get(b)) {
            return false;
        }
    }
    return true;
}

BrushPreset SamplePreset() {
    BrushPreset preset;
    preset.id = "user_brush_file";
    preset.name = "Pincel de teste";
    preset.category = "Custom";
    preset.params.size = 37.5;
    preset.params.spacing = 0.42;
    preset.params.density = 0.8;
    preset.tool_panel_hidden = {BrushParamId::Size, BrushParamId::Density, BrushParamId::Spacing};

    preset.params.custom_tip = BrushTip::FromMask(8, 6, std::vector<uint8_t>(48, 200), "ponta");
    preset.params.tip_frames = {preset.params.custom_tip,
                                BrushTip::FromMask(8, 6, std::vector<uint8_t>(48, 90), "quadro")};
    preset.params.texture = BrushTip::FromMask(4, 4, std::vector<uint8_t>(16, 60), "textura");
    return preset;
}

void TestHiddenJson() {
    std::cout << "[1] controles escondidos: escreve e le no JSON\n";
    BrushPreset preset = SamplePreset();
    const std::string json = BrushPresetsJson({preset});
    assert(json.find("tool_panel_hidden") != std::string::npos);

    std::vector<BrushPreset> out;
    assert(ParseBrushPresetsJson(json, out));
    assert(out.size() == 1);
    assert(out[0].tool_panel_hidden == preset.tool_panel_hidden);

    BrushPreset empty = preset;
    empty.tool_panel_hidden.clear();
    out.clear();
    assert(ParseBrushPresetsJson(BrushPresetsJson({empty}), out));
    assert(out.size() == 1 && out[0].tool_panel_hidden.empty());
}

void TestRoundTrip() {
    std::cout << "[2] .drawbrush: ida e volta guarda mascaras e parametros bit a bit\n";
    const BrushPreset preset = SamplePreset();
    const std::string path = TempFile("draw_brush", ".drawbrush");
    assert(SaveBrushFile(path, preset));

    BrushPreset loaded;
    assert(LoadBrushFile(path, loaded));
    assert(!loaded.is_builtin);
    assert(loaded.name == preset.name && loaded.category == preset.category);
    assert(SameParams(loaded.params, preset.params));
    assert(loaded.tool_panel_hidden == preset.tool_panel_hidden);

    assert(loaded.params.custom_tip != nullptr);
    assert(loaded.params.custom_tip->Mask() == preset.params.custom_tip->Mask());
    assert(loaded.params.tip_frames.size() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        assert(loaded.params.tip_frames[i]->Mask() == preset.params.tip_frames[i]->Mask());
    }
    assert(loaded.params.texture != nullptr);
    assert(loaded.params.texture->Mask() == preset.params.texture->Mask());
    assert(loaded.tip_image_path.empty() && loaded.texture_path.empty());
    std::filesystem::remove(path);
}

void TestUnknownChunkSkipped() {
    std::cout << "[3] chunk desconhecido e pulado (compatibilidade para frente)\n";
    const BrushPreset preset = SamplePreset();
    const std::string path = TempFile("draw_brush_extra", ".drawbrush");
    assert(SaveBrushFile(path, preset));

    {
        std::ofstream out(path, std::ios::binary | std::ios::app);
        const uint32_t tag = MakeFourCC('J', 'U', 'N', 'K');
        const uint32_t size = 3;
        const uint8_t header[8] = {
            static_cast<uint8_t>(tag & 0xFFu), static_cast<uint8_t>((tag >> 8) & 0xFFu),
            static_cast<uint8_t>((tag >> 16) & 0xFFu), static_cast<uint8_t>((tag >> 24) & 0xFFu),
            static_cast<uint8_t>(size & 0xFFu), 0, 0, 0};
        out.write(reinterpret_cast<const char*>(header), sizeof(header));
        out.write("abc", 3);
    }

    BrushPreset loaded;
    assert(LoadBrushFile(path, loaded));
    assert(loaded.params.custom_tip && loaded.params.custom_tip->Mask() == preset.params.custom_tip->Mask());
    std::filesystem::remove(path);
}

std::vector<uint8_t> ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void WriteAll(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

void TestRejectsCorrupt() {
    std::cout << "[4] recusa magia, versao, truncamento, chunk enorme e mascara grande\n";
    const BrushPreset preset = SamplePreset();
    const std::string good = TempFile("draw_brush_good", ".drawbrush");
    assert(SaveBrushFile(good, preset));
    const std::vector<uint8_t> bytes = ReadAll(good);

    BrushPreset loaded;
    const std::string bad_magic = TempFile("draw_brush_magic", ".drawbrush");
    std::vector<uint8_t> copy = bytes;
    copy[0] ^= 0xFFu;
    WriteAll(bad_magic, copy);
    assert(!LoadBrushFile(bad_magic, loaded));
    std::filesystem::remove(bad_magic);

    const std::string bad_version = TempFile("draw_brush_version", ".drawbrush");
    copy = bytes;
    copy[sizeof(kBrushFileMagic)] = 0x02;   // versão 2, ainda não existe
    WriteAll(bad_version, copy);
    assert(!LoadBrushFile(bad_version, loaded));
    std::filesystem::remove(bad_version);

    const std::string truncated = TempFile("draw_brush_short", ".drawbrush");
    WriteAll(truncated, std::vector<uint8_t>(bytes.begin(), bytes.begin() + static_cast<long>(bytes.size() / 2)));
    assert(!LoadBrushFile(truncated, loaded));
    std::filesystem::remove(truncated);

    const std::string huge_chunk = TempFile("draw_brush_huge", ".drawbrush");
    copy = bytes;
    const uint32_t junk = MakeFourCC('J', 'U', 'N', 'K');
    const uint32_t huge = 0xFFFFFFFFu;
    for (int i = 0; i < 4; ++i) {
        copy.push_back(static_cast<uint8_t>((junk >> (i * 8)) & 0xFFu));
    }
    for (int i = 0; i < 4; ++i) {
        copy.push_back(static_cast<uint8_t>((huge >> (i * 8)) & 0xFFu));
    }
    WriteAll(huge_chunk, copy);
    assert(!LoadBrushFile(huge_chunk, loaded));
    std::filesystem::remove(huge_chunk);

    BrushPreset oversized = preset;
    oversized.params.custom_tip = BrushTip::FromMask(kBrushFileMaxMaskSide + 1, 1,
                                                     std::vector<uint8_t>(kBrushFileMaxMaskSide + 1, 255));
    const std::string big_path = TempFile("draw_brush_big", ".drawbrush");
    assert(!SaveBrushFile(big_path, oversized));
    std::filesystem::remove(big_path);

    // O arquivo bom continua bom depois das tentativas.
    assert(LoadBrushFile(good, loaded));
    std::filesystem::remove(good);
}

void TestRejectsDeepNesting() {
    std::cout << "[5] JSON aninhado acima do teto e recusado sem estourar a pilha\n";
    MiniJson::JsonValue value;
    const std::string at_limit = std::string(MiniJson::kMaxJsonDepth, '[') +
                                 std::string(MiniJson::kMaxJsonDepth, ']');
    assert(MiniJson::ParseJson(at_limit, value));
    const std::string past_limit = std::string(MiniJson::kMaxJsonDepth + 1, '[') +
                                   std::string(MiniJson::kMaxJsonDepth + 1, ']');
    assert(!MiniJson::ParseJson(past_limit, value));
    const std::string runaway(1000000, '[');
    assert(!MiniJson::ParseJson(runaway, value));
    std::vector<BrushPreset> presets;
    assert(!ParseBrushPresetsJson(runaway, presets));
}

} // namespace

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    TestHiddenJson();
    TestRoundTrip();
    TestUnknownChunkSkipped();
    TestRejectsCorrupt();
    TestRejectsDeepNesting();
    std::cout << "OK\n";
    return 0;
}
