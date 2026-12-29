#pragma once

#include "../../brush/brush_preset.hpp"
#include "../../io/assets_pack.hpp"
#include "../../io/palette_library.hpp"
#include <QString>
#include <vector>

class QWidget;

namespace Draw {

// F40f — importar/exportar a biblioteca num pacote .drawassets (pincéis, texturas e paletas).
struct AssetsPackImportReport {
    bool ok = false;
    QString error;
    std::vector<BrushPreset> presets;    // prontos para BrushManager::AddPresets
    std::vector<PaletteAsset> palettes;  // prontos para AddPaletteAssets
    int added_textures = 0;
    int skipped_invalid = 0;
    int skipped_duplicates = 0;
};

// Lê o pacote, grava as texturas na biblioteca (<config>/textures) e devolve pincéis/paletas para
// quem chama acrescentar (sem tocar no BrushManager nem em settings).
[[nodiscard]] AssetsPackImportReport ImportAssetsPackFile(const QString& path);

// Exportar "todos": pincéis personalizados do BrushManager, texturas da pasta e as paletas dadas.
void ExportAllAssetsPackInteractive(QWidget* parent, const std::vector<PaletteAsset>& palettes);
// Exportar um conjunto já montado (ex.: a textura selecionada na biblioteca de texturas).
void ExportAssetsPackInteractive(QWidget* parent, const AssetsPack& assets, const QString& suggested_name);

} // namespace Draw
