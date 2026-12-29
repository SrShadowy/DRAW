#include "assets_pack_ui.hpp"
#include "../../brush/brush_manager.hpp"
#include "../../io/library_asset_id.hpp"
#include "../../io/texture_library.hpp"
#include "../common/ui_text.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <algorithm>
#include <filesystem>
#include <string>
#include <unordered_map>

namespace Draw {

namespace {

std::string TextureStoreDir() {
    return (std::filesystem::path(BrushManager::ConfigDirectory()) / kTextureStoreFolder).string();
}

bool SameTextureContent(const TextureAsset& a, const TextureAsset& b) {
    return a.name == b.name && a.tags == b.tags && a.HasMask() && b.HasMask() &&
           a.mask->Width() == b.mask->Width() && a.mask->Height() == b.mask->Height() &&
           a.mask->Mask() == b.mask->Mask();
}

} // namespace

AssetsPackImportReport ImportAssetsPackFile(const QString& path) {
    AssetsPackImportReport report;
    AssetsPackReadResult pack = LoadAssetsPack(path.toStdString());
    if (!pack.ok) {
        report.error = UiText::tr("Pacote .drawassets inválido ou corrompido.");
        return report;
    }
    report.skipped_invalid = pack.skipped_invalid;

    // Texturas primeiro, para o pincel importado continuar apontando para o id certo.
    std::vector<TextureAsset> existing = LoadTextureStore(TextureStoreDir());
    std::unordered_map<std::string, std::string> id_map;
    for (TextureAsset& texture : pack.textures) {
        SanitizeTextureAsset(texture);
        if (!texture.HasMask()) {
            ++report.skipped_invalid;
            continue;
        }
        const std::string old_id = texture.id;
        // O mesmo conteúdo pode ter entrado antes com outro id: é o que evita uma cópia a cada importação.
        const auto same = std::find_if(existing.begin(), existing.end(), [&texture](const TextureAsset& other) {
            return SameTextureContent(other, texture);
        });
        if (same != existing.end()) {
            id_map[old_id] = same->id;
            ++report.skipped_duplicates;
            continue;
        }
        const bool id_taken = std::any_of(existing.begin(), existing.end(), [&old_id](const TextureAsset& other) {
            return other.id == old_id;
        });
        if (id_taken) {
            texture.id = NewLibraryAssetId(texture.name);
        }
        if (!SaveTextureAsset(TextureStoreDir(), texture)) {
            ++report.skipped_invalid;
            continue;
        }
        id_map[old_id] = texture.id;
        existing.push_back(texture);
        ++report.added_textures;
    }

    const QString stem = QFileInfo(path).completeBaseName();
    int index = 0;
    for (BrushPreset& preset : pack.brushes) {
        ++index;
        if (!preset.texture_library_id.empty()) {
            const auto mapped = id_map.find(preset.texture_library_id);
            if (mapped != id_map.end()) {
                preset.texture_library_id = mapped->second;
            }
        }
        if (preset.name.empty()) {
            preset.name = QString("%1 %2").arg(stem).arg(index).toStdString();
        }
        preset.id = "import_" + NewLibraryAssetId(stem.toStdString());
        preset.tip_image_path.clear();
        preset.tip_frame_paths.clear();
        preset.texture_path.clear();
        preset.is_builtin = false;
        report.presets.push_back(std::move(preset));
    }
    report.palettes = std::move(pack.palettes);
    report.ok = !report.presets.empty() || !report.palettes.empty() || report.added_textures > 0;
    if (!report.ok) {
        report.error = UiText::tr("Nenhum recurso abriu do pacote.");
    }
    return report;
}

void ExportAssetsPackInteractive(QWidget* parent, const AssetsPack& assets, const QString& suggested_name) {
    if (assets.Empty()) {
        QMessageBox::information(parent, UiText::tr("Exportar Biblioteca"),
                                 UiText::tr("Não há recursos para exportar."));
        return;
    }
    QString path = QFileDialog::getSaveFileName(
        parent, UiText::tr("Exportar Biblioteca"), suggested_name,
        UiText::tr("Pacote de Recursos DRAW (*.drawassets)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".drawassets");
    }
    if (!SaveAssetsPack(path.toStdString(), assets)) {
        QMessageBox::warning(parent, UiText::tr("Exportar Biblioteca"),
                             UiText::tr("Não foi possível gravar o arquivo .drawassets."));
        return;
    }
    QMessageBox::information(
        parent, UiText::tr("Exportar Biblioteca"),
        UiText::tr("%1 pincel(is), %2 textura(s) e %3 paleta(s) exportados.")
            .arg(assets.brushes.size())
            .arg(assets.textures.size())
            .arg(assets.palettes.size()));
}

void ExportAllAssetsPackInteractive(QWidget* parent, const std::vector<PaletteAsset>& palettes) {
    AssetsPack assets;
    for (const BrushPreset& preset : BrushManager::Instance().Presets()) {
        if (!preset.is_builtin) {
            assets.brushes.push_back(preset);
        }
    }
    assets.textures = LoadTextureStore(TextureStoreDir());
    assets.palettes = palettes;
    ExportAssetsPackInteractive(parent, assets, UiText::tr("Minha Biblioteca.drawassets"));
}

} // namespace Draw
