#pragma once

#include "../core/canvas/canvas.hpp"
#include "raster_image_codec.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F42 — formato de arquivo da exportação. Só PNG guarda transparência; PSD e PSB levam as
// camadas (PsdWriter) e ficam de fora do camada por camada; no PDF cada camada vira uma página.
// Os valores vão para o disco: só cresce no fim.
enum class ExportFormat : uint8_t { Png = 0, Jpeg = 1, Bmp = 2, Psd = 3, Psb = 4, Pdf = 5 };
inline constexpr ExportFormat kMaxExportFormat = ExportFormat::Pdf;

[[nodiscard]] constexpr bool FormatKeepsAlpha(ExportFormat format) noexcept {
    return format == ExportFormat::Png;
}
// O arquivo leva as camadas do documento, no tamanho dele.
[[nodiscard]] constexpr bool FormatKeepsLayers(ExportFormat format) noexcept {
    return format == ExportFormat::Psd || format == ExportFormat::Psb;
}
// Extensão com o ponto (".png").
[[nodiscard]] const char* ExportExtension(ExportFormat format) noexcept;

// F42b — exportar camada por camada: um arquivo por camada, cada um com a camada sozinha como
// aparece (opacidade, a das pastas acima e a máscara aplicadas), em modo Normal. Só leitura: nada
// do documento muda. Fora do app se perdem o modo de mesclagem, o recorte (clipping) e as pastas
// (viram prefixo no nome: "Pasta - Camada").
enum class LayerExportScope : uint8_t { Visible = 0, All = 1, Selected = 2 };
inline constexpr LayerExportScope kMaxLayerExportScope = LayerExportScope::Selected;

struct LayerExportEntry {
    int layer_id = 0;
    std::string name;   // sem extensão; já serve de nome de arquivo e é único na lista
};

// Camadas que saem, de baixo para cima. Pastas não viram arquivo; com Selected, uma pasta
// selecionada leva tudo o que está dentro dela.
[[nodiscard]] std::vector<LayerExportEntry> PlanLayerExport(const Canvas& canvas, LayerExportScope scope,
                                                            const std::vector<int>& selected_ids);

// A camada sozinha, no tamanho do documento. `with_paper` = sobre a cor do papel (formatos sem alfa).
[[nodiscard]] RasterImageBuffer RenderLayerToRgba(const Canvas& canvas, int layer_id, bool with_paper);

// `<pasta>/<prefixo>_<nome><extensão>` de cada entrada (sem prefixo, só o nome).
[[nodiscard]] std::vector<std::string> LayerExportPaths(const std::vector<LayerExportEntry>& entries,
                                                        const std::string& folder, const std::string& prefix,
                                                        ExportFormat format);

// Troca o que um sistema de arquivos não aceita (/ \ : * ? " < > | e controle) por '_' e tira
// pontos e espaços do fim (Windows). Vazio vira "Camada".
[[nodiscard]] std::string SanitizeFileStem(const std::string& name);

} // namespace Draw
