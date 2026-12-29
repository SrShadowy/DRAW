// F40f — pacote .drawassets (pincéis, texturas e paletas num fluxo zlib): ida e volta, formato
// irmão do .drawbrushes, tetos de bomba zip, entrada ruim pulada e as outras abrindo.
#include "../src/io/assets_pack.hpp"
#include "../src/io/brush_file.hpp"
#include "../src/io/palette_library.hpp"
#include "../src/io/texture_library.hpp"

#include <zlib.h>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

constexpr std::size_t kU32 = sizeof(uint32_t);
constexpr std::size_t kHeaderBytes = sizeof(kAssetsPackMagic) + 3 * kU32;
constexpr std::size_t kVersionAt = sizeof(kAssetsPackMagic);
constexpr std::size_t kCountAt = kVersionAt + kU32;
constexpr std::size_t kRawSizeAt = kCountAt + kU32;

void PutU32(std::vector<uint8_t>& bytes, std::size_t at, uint32_t value) {
    for (std::size_t i = 0; i < kU32; ++i) {
        bytes[at + i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFFu);
    }
}

void AppendU32(std::vector<uint8_t>& out, uint32_t value) {
    for (std::size_t i = 0; i < kU32; ++i) {
        out.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFFu));
    }
}

void AppendEntry(std::vector<uint8_t>& raw, uint8_t kind, const std::vector<uint8_t>& body) {
    raw.push_back(kind);
    AppendU32(raw, static_cast<uint32_t>(body.size()));
    raw.insert(raw.end(), body.begin(), body.end());
}

std::vector<uint8_t> CompressPack(const std::vector<uint8_t>& raw, uint32_t count) {
    std::vector<uint8_t> bytes(kAssetsPackMagic, kAssetsPackMagic + sizeof(kAssetsPackMagic));
    AppendU32(bytes, kAssetsPackVersion);
    AppendU32(bytes, count);
    AppendU32(bytes, static_cast<uint32_t>(raw.size()));
    uLongf comp_len = compressBound(static_cast<uLong>(raw.size()));
    bytes.resize(kHeaderBytes + comp_len);
    const int z = compress2(bytes.data() + kHeaderBytes, &comp_len, raw.data(),
                            static_cast<uLong>(raw.size()), kAssetsPackZlibLevel);
    assert(z == Z_OK);
    bytes.resize(kHeaderBytes + comp_len);
    return bytes;
}

std::shared_ptr<BrushTip> Mask(int side, uint8_t value) {
    return BrushTip::FromMask(side, side, std::vector<uint8_t>(static_cast<size_t>(side) * side, value),
                              "m");
}

BrushPreset MakeBrush(const std::string& id, const std::string& texture_id) {
    BrushPreset preset;
    preset.id = id;
    preset.name = "Pincel " + id;
    preset.texture_library_id = texture_id;
    preset.params.size = 33;
    preset.params.texture = Mask(4, 90);
    return preset;
}

TextureAsset MakeTexture(const std::string& id, uint8_t value) {
    TextureAsset texture;
    texture.id = id;
    texture.name = "Textura " + id;
    texture.tags = {"grao"};
    texture.mask = Mask(5, value);
    return texture;
}

PaletteAsset MakePalette(const std::string& id) {
    PaletteAsset palette;
    palette.id = id;
    palette.name = "Paleta " + id;
    palette.tags = {"estudo", "quente"};
    palette.colors = {Color32(255, 0, 0, 255), Color32(0, 0, 255, 128)};
    return palette;
}

void TestRoundTrip() {
    std::cout << "[1] pacote .drawassets: ida e volta de pincel, textura e paleta..." << std::endl;
    AssetsPack assets;
    assets.brushes = {MakeBrush("a", "grao"), MakeBrush("b", "")};
    assets.textures = {MakeTexture("grao", 170)};
    assets.palettes = {MakePalette("quentes")};
    std::vector<uint8_t> bytes;
    assert(AssetsPackBytes(assets, bytes));
    assert(bytes.size() > kHeaderBytes);
    assert(std::memcmp(bytes.data(), kAssetsPackMagic, sizeof(kAssetsPackMagic)) == 0);

    AssetsPackReadResult read = ParseAssetsPackBytes(bytes.data(), bytes.size());
    assert(read.ok && read.skipped_invalid == 0);
    assert(read.brushes.size() == 2 && read.brushes[0].id == "a" &&
           read.brushes[0].texture_library_id == "grao");
    assert(read.brushes[0].params.texture &&
           read.brushes[0].params.texture->Mask() == std::vector<uint8_t>(16, 90));
    assert(read.textures.size() == 1 && read.textures[0].id == "grao" &&
           read.textures[0].mask->Mask() == std::vector<uint8_t>(25, 170));
    assert(read.palettes.size() == 1 && read.palettes[0].id == "quentes");
    assert(read.palettes[0].tags == std::vector<std::string>({"estudo", "quente"}));
    assert(read.palettes[0].colors == assets.palettes[0].colors);

    // O arquivo em disco é o mesmo pacote.
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) /
                                      ("draw_assets_pack_" + std::to_string(std::rand()));
    std::filesystem::create_directories(dir, ec);
    const std::string path = (dir / "lib.drawassets").string();
    assert(SaveAssetsPack(path, assets));
    AssetsPackReadResult from_file = LoadAssetsPack(path);
    assert(from_file.ok && from_file.brushes.size() == 2 && from_file.textures.size() == 1 &&
           from_file.palettes.size() == 1);
    std::filesystem::remove_all(dir, ec);

    AssetsPack empty;
    std::vector<uint8_t> empty_bytes;
    assert(!AssetsPackBytes(empty, empty_bytes));
}

void TestCapsAndBadEntries() {
    std::cout << "[2] tetos de bomba zip, cabeçalho e entradas ruins puladas..." << std::endl;
    AssetsPack assets;
    assets.brushes = {MakeBrush("a", "")};
    std::vector<uint8_t> bytes;
    assert(AssetsPackBytes(assets, bytes));

    auto bad = bytes;
    bad[0] = 'X';
    assert(!ParseAssetsPackBytes(bad.data(), bad.size()).ok);
    bad = bytes;
    PutU32(bad, kVersionAt, 99);
    assert(!ParseAssetsPackBytes(bad.data(), bad.size()).ok);
    bad = bytes;
    PutU32(bad, kCountAt, 0);
    assert(!ParseAssetsPackBytes(bad.data(), bad.size()).ok);
    bad = bytes;
    PutU32(bad, kCountAt, kAssetsPackMaxEntries + 1);
    assert(!ParseAssetsPackBytes(bad.data(), bad.size()).ok);
    bad = bytes;
    PutU32(bad, kRawSizeAt, static_cast<uint32_t>(kAssetsPackMaxRawBytes + 1));
    assert(!ParseAssetsPackBytes(bad.data(), bad.size()).ok);
    assert(!ParseAssetsPackBytes(bytes.data(), bytes.size() - 4).ok);
    assert(!ParseAssetsPackBytes(bytes.data(), kHeaderBytes - 1).ok);

    // Fluxo manual: pincel válido, textura quebrada, tipo desconhecido e paleta válida.
    std::vector<uint8_t> raw;
    std::vector<uint8_t> brush_body;
    assert(BrushFileBytes(MakeBrush("ok", ""), brush_body, Z_NO_COMPRESSION));
    AppendEntry(raw, static_cast<uint8_t>(AssetsPackKind::Brush), brush_body);
    AppendEntry(raw, static_cast<uint8_t>(AssetsPackKind::Texture), {'l', 'i', 'x', 'o'});
    AppendEntry(raw, 77, {1, 2, 3});
    std::vector<uint8_t> palette_body;
    PaletteLibrary single;
    single.palettes = {MakePalette("ok_pal")};
    PaletteLibraryIO::Append(palette_body, single);
    AppendEntry(raw, static_cast<uint8_t>(AssetsPackKind::Palette), palette_body);
    const std::vector<uint8_t> packed = CompressPack(raw, 4);
    AssetsPackReadResult read = ParseAssetsPackBytes(packed.data(), packed.size());
    assert(read.ok);
    assert(read.skipped_invalid == 2);
    assert(read.brushes.size() == 1 && read.brushes[0].id == "ok");
    assert(read.palettes.size() == 1 && read.palettes[0].id == "ok_pal");
    assert(read.textures.empty());

    // Contagem maior do que o fluxo tem = recusado inteiro (não aceita pacote pela metade).
    const std::vector<uint8_t> short_count = CompressPack(raw, 5);
    assert(!ParseAssetsPackBytes(short_count.data(), short_count.size()).ok);
    // Entrada que passa do fim do fluxo também.
    std::vector<uint8_t> overrun = raw;
    PutU32(overrun, 1, 999999);
    const std::vector<uint8_t> over_packed = CompressPack(overrun, 4);
    assert(!ParseAssetsPackBytes(over_packed.data(), over_packed.size()).ok);
}

} // namespace

int main(int /*argc*/, char** /*argv*/) {
    TestRoundTrip();
    TestCapsAndBadEntries();
    std::cout << "AssetsPack: OK\n";
    return 0;
}
