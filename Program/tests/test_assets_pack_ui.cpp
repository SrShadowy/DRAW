// F40f — importar o pacote .drawassets pela interface: texturas entram na pasta com id único,
// pincéis apontam para a textura importada, paletas voltam para a pessoa e o repetido é pulado.
#include "../src/ui/brush/assets_pack_ui.hpp"
#include "../src/io/assets_pack.hpp"
#include "../src/io/texture_library.hpp"
#include "../src/brush/brush_manager.hpp"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace Draw;

namespace {

std::shared_ptr<BrushTip> Mask(int side, uint8_t value) {
    return BrushTip::FromMask(side, side, std::vector<uint8_t>(static_cast<size_t>(side) * side, value),
                              "m");
}

BrushPreset BrushWithTexture(const std::string& id, const std::string& texture_id) {
    BrushPreset preset;
    preset.id = id;
    preset.name = "Pincel";
    preset.texture_library_id = texture_id;
    preset.params.texture = Mask(3, 40);
    return preset;
}

TextureAsset TextureWith(const std::string& id, uint8_t value) {
    TextureAsset texture;
    texture.id = id;
    texture.name = "Grão";
    texture.tags = {"papel"};
    texture.mask = Mask(4, value);
    return texture;
}

PaletteAsset PaletteWith(const std::string& id) {
    PaletteAsset palette;
    palette.id = id;
    palette.name = "Quentes";
    palette.tags = {"quente"};
    palette.colors = {Color32(200, 10, 10, 255)};
    return palette;
}

void TestImportPack() {
    std::cout << "[1] importar .drawassets: textura na pasta, pincel remapeado, repetido pulado..."
              << std::endl;
    QTemporaryDir dir;
    assert(dir.isValid());
    const std::string old_config = BrushManager::ConfigDirectory();
    BrushManager::SetConfigDirectory(dir.path().toStdString());

    AssetsPack pack;
    pack.brushes = {BrushWithTexture("a", "grao")};
    pack.textures = {TextureWith("grao", 120)};
    pack.palettes = {PaletteWith("quentes")};
    const QString pack_path = dir.filePath(QStringLiteral("lib.drawassets"));
    assert(SaveAssetsPack(pack_path.toStdString(), pack));

    AssetsPackImportReport report = ImportAssetsPackFile(pack_path);
    assert(report.ok);
    assert(report.added_textures == 1);
    assert(report.skipped_invalid == 0 && report.skipped_duplicates == 0);
    assert(report.presets.size() == 1);
    assert(report.presets[0].texture_library_id == "grao");
    assert(report.presets[0].id != "a");
    assert(!report.presets[0].is_builtin);
    assert(report.palettes.size() == 1 && report.palettes[0].id == "quentes");
    const auto stored = LoadTextureStore(
        (std::filesystem::path(dir.path().toStdString()) / kTextureStoreFolder).string());
    assert(stored.size() == 1 && stored[0].id == "grao");
    assert(stored[0].mask->Mask() == std::vector<uint8_t>(16, 120));

    // Reimportar: a textura idêntica é pulada (conta), o pincel novo entra com id próprio.
    AssetsPackImportReport again = ImportAssetsPackFile(pack_path);
    assert(again.ok);
    assert(again.added_textures == 0);
    assert(again.skipped_duplicates == 1);
    assert(again.presets.size() == 1);
    assert(again.presets[0].id != report.presets[0].id);
    assert(again.presets[0].texture_library_id == "grao");

    // Mesmo id com conteúdo diferente: ganha id novo e o pincel passa a apontar para ele.
    AssetsPack changed;
    changed.textures = {TextureWith("grao", 240)};
    changed.brushes = {BrushWithTexture("b", "grao")};
    assert(SaveAssetsPack(pack_path.toStdString(), changed));
    AssetsPackImportReport collided = ImportAssetsPackFile(pack_path);
    assert(collided.ok);
    assert(collided.added_textures == 1);
    assert(collided.presets.size() == 1);
    assert(collided.presets[0].texture_library_id != "grao");
    const auto after = LoadTextureStore(
        (std::filesystem::path(dir.path().toStdString()) / kTextureStoreFolder).string());
    assert(after.size() == 2);
    // De novo o mesmo pacote: reconhece a que entrou com outro id, sem criar mais uma cópia.
    AssetsPackImportReport repeated = ImportAssetsPackFile(pack_path);
    assert(repeated.ok && repeated.added_textures == 0 && repeated.skipped_duplicates == 1);
    assert(repeated.presets[0].texture_library_id == collided.presets[0].texture_library_id);

    // Pacote inválido devolve erro e não toca em nada.
    const QString bad_path = dir.filePath(QStringLiteral("ruim.drawassets"));
    {
        std::ofstream out(bad_path.toStdString(), std::ios::binary);
        out << "nao e pacote";
    }
    AssetsPackImportReport bad = ImportAssetsPackFile(bad_path);
    assert(!bad.ok);
    assert(!bad.error.isEmpty());
    assert(bad.presets.empty() && bad.palettes.empty() && bad.added_textures == 0);

    BrushManager::SetConfigDirectory(old_config);
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QCoreApplication app(argc, argv);
    TestImportPack();
    std::cout << "[PASS] AssetsPackUi: all 1 checks passed." << std::endl;
    return 0;
}
