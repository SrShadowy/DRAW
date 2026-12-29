// F40d — biblioteca de texturas compartilhadas (arquivo .drawtexture e pasta) e paletas nomeadas
// (bloco DRAW_PAL1 no settings.bin), com limites de entrada hostil e restauração do pincel.
#include "../src/io/texture_library.hpp"
#include "../src/io/reference_library.hpp"
#include "../src/io/library_asset_id.hpp"
#include "../src/io/palette_library.hpp"
#include "../src/io/brush_store.hpp"
#include "../src/brush/brush_manager.hpp"
#include "../src/brush/brush_preset.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;
namespace fs = std::filesystem;

namespace {

fs::path TempDir(const char* stem) {
    std::error_code ec;
    fs::path base = fs::temp_directory_path(ec);
    if (ec) {
        base = "/tmp";
    }
    const fs::path dir = base / (std::string(stem) + "_" + std::to_string(std::rand()));
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir;
}

std::shared_ptr<BrushTip> TextureMask(int side, uint8_t value) {
    return BrushTip::FromMask(side, side, std::vector<uint8_t>(static_cast<size_t>(side) * side, value),
                              "mascara");
}

TextureAsset MakeTexture(const std::string& id, const std::string& name, uint8_t value) {
    TextureAsset asset;
    asset.id = id;
    asset.name = name;
    asset.tags = {"grao", "papel", "grao"};
    asset.mask = TextureMask(4, value);
    return asset;
}

void TestTextureRoundTripAndStore() {
    std::cout << "[1] textura: ida e volta, pasta e arquivo quebrado pulado..." << std::endl;
    const fs::path temp = TempDir("draw_textures");
    const std::string store = (temp / kTextureStoreFolder).string();

    TextureAsset original = MakeTexture("grao_fino", "Grão fino", 177);
    std::vector<uint8_t> bytes;
    assert(TextureFileBytes(original, bytes));
    TextureAsset parsed;
    assert(ParseTextureFileBytes(bytes.data(), bytes.size(), parsed));
    assert(parsed.id == original.id && parsed.name == original.name);
    assert(parsed.tags == std::vector<std::string>({"grao", "papel"}));
    assert(parsed.mask && parsed.mask->Width() == 4 && parsed.mask->Height() == 4);
    assert(parsed.mask->Mask() == original.mask->Mask());

    // Assinatura errada, truncado e versão diferente não abrem.
    auto bad = bytes;
    bad[0] = 'X';
    TextureAsset rejected;
    assert(!ParseTextureFileBytes(bad.data(), bad.size(), rejected));
    assert(!ParseTextureFileBytes(bytes.data(), bytes.size() / 2, rejected));
    bad = bytes;
    bad[sizeof(kTextureFileMagic)] = 99;
    assert(!ParseTextureFileBytes(bad.data(), bad.size(), rejected));

    // Pasta: salva, edita e recarrega em ordem; entrada quebrada e id repetido ficam de fora.
    assert(SaveTextureAsset(store, original));
    TextureAsset second = MakeTexture("tela", "Tela", 40);
    second.tags = {"tecido"};
    assert(SaveTextureAsset(store, second));
    TextureAsset renamed = original;
    renamed.name = "Grão renovado";
    renamed.tags = {"novo"};
    assert(SaveTextureAsset(store, renamed));

    const fs::path broken = fs::path(store) / "quebrada.drawtexture";
    {
        std::ofstream out(broken, std::ios::binary);
        out << "nao e textura";
    }
    const fs::path duplicate = fs::path(store) / "copia.drawtexture";
    assert(fs::copy_file(fs::path(store) / TextureAssetFileName("grao_fino"), duplicate));

    const std::vector<TextureAsset> loaded = LoadTextureStore(store);
    assert(loaded.size() == 2);
    assert(loaded[0].id == "grao_fino" && loaded[0].name == "Grão renovado");
    assert(loaded[0].tags == std::vector<std::string>({"novo"}));
    assert(loaded[1].id == "tela" && loaded[1].name == "Tela");
    assert(loaded[0].mask->Mask() == original.mask->Mask());

    // Saneamento: nome vazio vira padrão, tags em excesso/repetidas somem, máscara grande demais cai.
    TextureAsset wild = MakeTexture("x", "", 10);
    wild.tags.clear();
    for (int i = 0; i < 40; ++i) {
        wild.tags.push_back("t" + std::to_string(i));
    }
    wild.tags.insert(wild.tags.begin(), "t1");
    wild.mask = TextureMask(kTextureAssetMaxSide + 2, 10);
    SanitizeTextureAsset(wild);
    assert(!wild.name.empty());
    assert(wild.tags.size() == kTextureAssetMaxTags);
    assert(std::find(wild.tags.begin(), wild.tags.end(), "t1") != wild.tags.end());
    assert(!wild.HasMask());

    // Remoção apaga o arquivo da textura e não mexe nas outras.
    assert(RemoveTextureAsset(store, "tela"));
    assert(LoadTextureStore(store).size() == 1);
    assert(!RemoveTextureAsset(store, "nao_existe"));
}

void TestPaletteLibraryBlock() {
    std::cout << "[2] paletas nomeadas: bloco, CRC, limites e junção..." << std::endl;
    PaletteLibrary library;
    PaletteAsset a;
    a.id = "tons_quentes";
    a.name = "Tons quentes";
    a.tags = {"quente", "pele"};
    a.colors = {Color32(255, 0, 0, 255), Color32(0, 0, 0, 0), Color32(10, 20, 30, 128)};
    PaletteAsset b;
    b.id = "vazia";
    b.name = "Vazia";
    library.palettes = {a, b};

    std::vector<uint8_t> bytes;
    PaletteLibraryIO::Append(bytes, library);
    PaletteLibrary parsed;
    assert(PaletteLibraryIO::Read(bytes.data(), bytes.size(), parsed));
    assert(parsed == library);   // cor transparente (alpha 0) continua na paleta

    // Versão, CRC e truncado são recusados sem tocar na saída.
    PaletteLibrary keep;
    keep.palettes = {b};
    auto bad = bytes;
    bad[sizeof(kPaletteLibraryChunkMagic)] ^= 0xFF;
    assert(!PaletteLibraryIO::Read(bad.data(), bad.size(), keep));
    assert(keep.palettes.size() == 1 && keep.palettes[0].id == "vazia");
    bad = bytes;
    bad.back() ^= 0xFF;
    assert(!PaletteLibraryIO::Read(bad.data(), bad.size(), keep));
    assert(!PaletteLibraryIO::Read(bytes.data(), bytes.size() - 3, keep));
    assert(!PaletteLibraryIO::Read(bytes.data(), 4, keep));

    // Junção: a de mesmo conteúdo pula, id vazio ganha um livre, ordem preservada.
    PaletteLibrary target;
    PaletteAsset existing = a;
    target.palettes = {existing};
    PaletteAsset fresh = b;
    PaletteAsset idless;
    idless.name = "Sem id";
    idless.colors = {Color32(1, 2, 3, 255)};
    const int added = AddPaletteAssets(target, {a, fresh, idless});
    assert(added == 2);
    assert(target.palettes.size() == 3);
    assert(target.palettes[0].id == "tons_quentes");
    assert(target.palettes[1].id == "vazia");
    assert(!target.palettes[2].id.empty());

    // "Minha paleta" de outra pessoa: mesmo id e outras cores entra; a mesma, de novo, não.
    PaletteAsset from_friend = a;
    from_friend.colors = {Color32(0, 0, 255, 255)};
    assert(AddPaletteAssets(target, {from_friend}) == 1);
    assert(target.palettes[3].colors == from_friend.colors && target.palettes[3].id != a.id);
    assert(AddPaletteAssets(target, {from_friend}) == 0);

    // Limites: nome/tag longos cortam; quantidade de cores corta; contagem de paletas corta.
    PaletteAsset long_asset;
    long_asset.id = std::string(kPaletteAssetIdMaxChars + 10, 'i');
    long_asset.name = std::string(kPaletteAssetNameMaxChars + 10, 'n');
    for (int i = 0; i < 30; ++i) {
        long_asset.tags.push_back("t" + std::to_string(i) + std::string(kPaletteAssetTagMaxChars + 5, 'g'));
    }
    long_asset.colors.assign(kPaletteAssetMaxColors + 20, Color32(9, 8, 7, 255));
    SanitizePaletteAsset(long_asset);
    assert(long_asset.id.size() == kPaletteAssetIdMaxChars);
    assert(long_asset.name.size() == kPaletteAssetNameMaxChars);
    assert(long_asset.tags.size() == kPaletteAssetMaxTags);
    assert(long_asset.colors.size() == kPaletteAssetMaxColors);
}

void TestPaletteFile() {
    std::cout << "[3] paletas nomeadas no arquivo próprio: a biblioteca cheia abre de volta..." << std::endl;
    const std::string path = (TempDir("draw_palettes") / "palettes.bin").string();
    PaletteLibrary full;
    for (size_t i = 0; i < kPaletteAssetMaxCount; ++i) {
        const std::string number = std::to_string(i);
        PaletteAsset palette;
        palette.id = number + std::string(kPaletteAssetIdMaxChars - number.size(), 'i');
        palette.name = std::string(kPaletteAssetNameMaxChars, 'n');
        for (size_t t = 0; t < kPaletteAssetMaxTags; ++t) {
            const std::string tag = std::to_string(t);
            palette.tags.push_back(tag + std::string(kPaletteAssetTagMaxChars - tag.size(), 't'));
        }
        palette.colors.assign(kPaletteAssetMaxColors, Color32(1, 2, 3, 255));
        full.palettes.push_back(palette);
    }
    assert(PaletteLibraryIO::Save(path, full));
    PaletteLibrary loaded;
    assert(PaletteLibraryIO::Load(path, loaded));
    assert(loaded == full);
    assert(!PaletteLibraryIO::Load(path + ".nao_existe", loaded));
    assert(loaded == full);   // recusado não toca na saída
}

void TestBrushUsesLibraryTexture() {
    std::cout << "[5] pincel: textura da biblioteca vence; id sumido fica com a cópia embutida..." << std::endl;
    const std::string config = TempDir("draw_brush_texture").string();
    const std::string old_config = BrushManager::ConfigDirectory();
    BrushManager::SetConfigDirectory(config);

    BrushPreset preset;
    preset.id = "user_textura";
    preset.name = "Texturizado";
    preset.category = "Custom";
    preset.texture_library_id = "grao_fino";
    preset.params.texture = TextureMask(3, 50);
    std::vector<BrushPreset> custom = {preset};
    assert(SaveBrushStore(BrushStoreDirectory(config), custom));

    const std::string store = (fs::path(config) / kTextureStoreFolder).string();
    assert(SaveTextureAsset(store, MakeTexture("grao_fino", "Grão", 200)));

    {
        BrushManager manager;
        const BrushPreset* loaded = nullptr;
        for (const BrushPreset& p : manager.Presets()) {
            if (!p.is_builtin && p.id == "user_textura") {
                loaded = &p;
            }
        }
        assert(loaded != nullptr);
        assert(loaded->texture_library_id == "grao_fino");
        assert(loaded->params.texture && loaded->params.texture->Width() == 4);
        assert(loaded->params.texture->Mask() == std::vector<uint8_t>(16, 200));
    }

    // Biblioteca sem o id: fica a cópia embutida do .drawbrush.
    assert(RemoveTextureAsset(store, "grao_fino"));
    {
        BrushManager manager;
        const BrushPreset* loaded = nullptr;
        for (const BrushPreset& p : manager.Presets()) {
            if (!p.is_builtin && p.id == "user_textura") {
                loaded = &p;
            }
        }
        assert(loaded != nullptr);
        assert(loaded->texture_library_id == "grao_fino");
        assert(loaded->params.texture && loaded->params.texture->Width() == 3);
        assert(loaded->params.texture->Mask() == std::vector<uint8_t>(9, 50));
    }
    BrushManager::SetConfigDirectory(old_config);
}

void TestFileNamesDoNotCollide() {
    std::cout << "[4] ids diferentes nunca caem no mesmo arquivo; id novo não se repete..." << std::endl;
    const std::string store = (TempDir("draw_names") / "textures").string();
    const std::vector<std::string> ids = {"Lã", "Lé", "Papel 1", "Papel.1", "papel_1", "布地", "木目", "Papel", "papel"};
    for (const std::string& id : ids) {
        assert(SaveTextureAsset(store, MakeTexture(id, id, 10)));
    }
    assert(LoadTextureStore(store).size() == ids.size());
    assert(ReferenceAssetFileName("Lã") != ReferenceAssetFileName("Lé"));
    assert(RemoveTextureAsset(store, "Lã"));
    assert(LoadTextureStore(store).size() == ids.size() - 1);

    const std::string first = NewLibraryAssetId("Papel");
    assert(first != NewLibraryAssetId("Papel"));   // a "Papel" de cada pessoa tem o seu id
    assert(TextureAssetFileName(first) == first + kTextureFileExtension);
    assert(NewLibraryAssetId(std::string(200, 'x')).size() <= kBrushTextureLibraryIdMaxChars);
}

void TestReferenceLibrary() {
    std::cout << "[6] referências: caminho + miniatura, pasta, quebrado pulado..." << std::endl;
    const fs::path refs = TempDir("draw_references");
    ReferenceAsset asset;
    asset.id = "estudo_1";
    asset.name = "Estudo";
    asset.path = "/imagens/estudo.png";
    asset.tags = {"maos", "anatomia", "maos"};
    asset.thumb_width = 2;
    asset.thumb_height = 1;
    asset.thumbnail_rgba = {255, 0, 0, 255, 0, 255, 0, 128};
    std::vector<uint8_t> bytes;
    assert(ReferenceFileBytes(asset, bytes));
    ReferenceAsset parsed;
    assert(ParseReferenceFileBytes(bytes.data(), bytes.size(), parsed));
    assert(parsed.id == asset.id && parsed.name == asset.name && parsed.path == asset.path);
    assert(parsed.tags == std::vector<std::string>({"maos", "anatomia"}));
    assert(parsed.HasThumbnail() && parsed.thumbnail_rgba == asset.thumbnail_rgba);

    // Entrada sem miniatura continua abrindo (só o caminho); dimensão grande demais é recusada.
    ReferenceAsset no_thumb = asset;
    no_thumb.id = "so_caminho";
    no_thumb.thumbnail_rgba.clear();
    no_thumb.thumb_width = 0;
    no_thumb.thumb_height = 0;
    assert(ReferenceFileBytes(no_thumb, bytes));
    assert(ParseReferenceFileBytes(bytes.data(), bytes.size(), parsed));
    assert(!parsed.HasThumbnail() && parsed.path == asset.path);

    auto bad = bytes;
    bad[0] = 'Z';
    assert(!ParseReferenceFileBytes(bad.data(), bad.size(), parsed));
    assert(!ParseReferenceFileBytes(bytes.data(), bytes.size() / 2, parsed));

    // Pasta library: salva, recarrega, pula quebrado e id repetido; remover apaga só o alvo.
    assert(SaveReferenceAsset(refs.string(), asset));
    assert(SaveReferenceAsset(refs.string(), no_thumb));
    const std::string store = ReferenceLibraryStoreDirectory(refs.string());
    {
        std::ofstream out(fs::path(store) / "quebrada.drawreference", std::ios::binary);
        out << "lixo";
    }
    assert(fs::copy_file(fs::path(store) / ReferenceAssetFileName("estudo_1"),
                         fs::path(store) / "copia.drawreference"));
    const std::vector<ReferenceAsset> loaded = LoadReferenceStore(refs.string());
    assert(loaded.size() == 2);
    assert(loaded[0].id == "estudo_1" && loaded[0].HasThumbnail());
    assert(loaded[1].id == "so_caminho" && !loaded[1].HasThumbnail());

    ReferenceAsset wild = asset;
    wild.id = std::string(kReferenceAssetIdMaxChars + 5, 'i');
    wild.name = std::string(kReferenceAssetNameMaxChars + 5, 'n');
    wild.path = std::string(kReferenceAssetPathMaxChars + 5, 'p');
    for (int i = 0; i < 30; ++i) {
        wild.tags.push_back("t" + std::to_string(i));
    }
    wild.thumb_width = kReferenceThumbMaxSide + 1;
    wild.thumbnail_rgba = {1, 2, 3, 4};
    SanitizeReferenceAsset(wild);
    assert(wild.id.size() == kReferenceAssetIdMaxChars);
    assert(wild.name.size() == kReferenceAssetNameMaxChars);
    assert(wild.path.size() == kReferenceAssetPathMaxChars);
    assert(wild.tags.size() == kReferenceAssetMaxTags);
    assert(!wild.HasThumbnail());

    assert(RemoveReferenceAsset(refs.string(), "so_caminho"));
    assert(LoadReferenceStore(refs.string()).size() == 1);
}

} // namespace

int main(int /*argc*/, char** /*argv*/) {
    TestTextureRoundTripAndStore();
    TestPaletteLibraryBlock();
    TestPaletteFile();
    TestFileNamesDoNotCollide();
    TestBrushUsesLibraryTexture();
    TestReferenceLibrary();
    std::cout << "F40d assets library: OK" << std::endl;
    return 0;
}
