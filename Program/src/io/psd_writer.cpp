#include "psd_writer.hpp"
#include "atomic_file.hpp"
#include "big_endian_writer.hpp"
#include "psd_channel_decoder.hpp"
#include "psd_format.hpp"
#include "psd_layer_effects.hpp"
#include "psd_layer_writer.hpp"
#include "../core/layers/layer_tree.hpp"
#include "../render/renderer.hpp"
#include "../core/base/ui_text_mark.hpp"

#include <array>
#include <cmath>
#include <limits>

namespace Draw {

namespace {

constexpr uint16_t kPsdMergedChannels = 4;          // R, G, B e o alfa da imagem achatada
constexpr size_t kPsdHeaderReservedBytes = 6;
constexpr uint32_t kPsdResolutionInfoBytes = 16;
constexpr uint16_t kPsdResolutionPixelsPerInch = 1;
constexpr uint16_t kPsdDisplayUnitInches = 1;
constexpr size_t kPsdEmptyResourceNameBytes = 2;    // Pascal vazio, completado a par
constexpr int kPsdResolutionAxes = 2;               // horizontal e vertical
const Color32 kPaperWhite(255, 255, 255, 255);

void WriteHeader(BigEndianWriter& out, int32_t width, int32_t height, const PsdWriteOptions& options) {
    out.Tag("8BPS");
    out.U16(static_cast<uint16_t>(options.variant));
    out.Zeros(kPsdHeaderReservedBytes);
    out.U16(kPsdMergedChannels);
    out.U32(static_cast<uint32_t>(height));
    out.U32(static_cast<uint32_t>(width));
    out.U16(options.sixteen_bits ? kPsdDepth16 : kPsdDepth8);
    out.U16(kPsdModeRgb);
}

// Recursos de imagem: só a resolução (DPI), horizontal e vertical iguais.
void WriteImageResources(BigEndianWriter& out, double dpi) {
    const auto fixed = static_cast<uint32_t>(std::lround(dpi * kPsdDpiFixedScale));
    const uint32_t resource_bytes = static_cast<uint32_t>(
        sizeof(uint32_t) + sizeof(uint16_t) + kPsdEmptyResourceNameBytes + sizeof(uint32_t)) + kPsdResolutionInfoBytes;
    out.U32(resource_bytes);
    out.Tag("8BIM");
    out.U16(kPsdResourceResolution);
    out.Zeros(kPsdEmptyResourceNameBytes);
    out.U32(kPsdResolutionInfoBytes);
    for (int axis = 0; axis < kPsdResolutionAxes; ++axis) {
        out.U32(fixed);
        out.U16(kPsdResolutionPixelsPerInch);
        out.U16(kPsdDisplayUnitInches);
    }
}

// A imagem achatada em PackBits: a composição do canvas (as mesmas camadas visíveis, sem o papel),
// uma faixa de ladrilhos por vez. A tabela de tamanhos de todas as linhas vem antes dos dados.
bool WriteMergedImage(BigEndianWriter& out, const Canvas& canvas, const PsdWriteOptions& options) {
    const int32_t width = canvas.Width();
    const int32_t height = canvas.Height();
    std::array<PsdRleChannel, kPsdMergedChannels> channels;
    std::array<std::vector<uint8_t>, kPsdMergedChannels> rows;
    for (auto& row : rows) {
        row.resize(static_cast<size_t>(width));
    }
    std::vector<Color32> band(static_cast<size_t>(width) * Tile::SIZE);
    std::vector<Color32> tile(Tile::PIXEL_COUNT);
    std::vector<TileRef> scratch;
    std::vector<uint8_t> wide;
    const LayerFilter visible = [&canvas](const Layer& layer) { return IsLayerEffectivelyVisible(canvas, layer); };

    for (int32_t ty = 0; ty * Tile::SIZE < height; ++ty) {
        const int32_t band_rows = std::min(Tile::SIZE, height - ty * Tile::SIZE);
        for (int32_t tx = 0; tx * Tile::SIZE < width; ++tx) {
            std::fill(tile.begin(), tile.end(), Color32::Transparent());
            Renderer::ComposeTileStraight(canvas, tx, ty, visible, scratch, tile.data());
            const int32_t cols = std::min(Tile::SIZE, width - tx * Tile::SIZE);
            for (int32_t y = 0; y < band_rows; ++y) {
                std::copy_n(tile.data() + static_cast<size_t>(y) * Tile::SIZE, cols,
                            band.data() + static_cast<size_t>(y) * width + static_cast<size_t>(tx) * Tile::SIZE);
            }
        }
        for (int32_t y = 0; y < band_rows; ++y) {
            const Color32* line = band.data() + static_cast<size_t>(y) * width;
            for (int32_t x = 0; x < width; ++x) {
                rows[0][x] = line[x].r;
                rows[1][x] = line[x].g;
                rows[2][x] = line[x].b;
                rows[3][x] = line[x].a;
            }
            for (size_t c = 0; c < kPsdMergedChannels; ++c) {
                channels[c].AddRowAtDepth(rows[c], options.sixteen_bits, wide);
            }
        }
    }

    out.U16(kPsdCompressionRle);
    for (const auto& channel : channels) {
        channel.WriteRowTable(out, options.variant);
    }
    for (const auto& channel : channels) {
        out.Bytes(channel.data.data(), channel.data.size());
    }
    return out.Good();
}

bool FitsPsd(const Canvas& canvas, PsdVariant variant) {
    return canvas.Width() > 0 && canvas.Height() > 0
        && static_cast<size_t>(canvas.Width()) <= PsdMaxDimension(variant)
        && static_cast<size_t>(canvas.Height()) <= PsdMaxDimension(variant);
}

} // namespace

PsdCompatibilityReport PsdWriter::CheckCompatibility(const Canvas& canvas, PsdVariant variant) {
    PsdCompatibilityReport report;
    if (!FitsPsd(canvas, variant)) {
        report.is_fully_representable = false;
        report.too_large = true;
        report.warnings.push_back(TranslateUiText("Draw::UiText", "O canvas passa de 30000 px de lado: o PSD não comporta. Escolha o PSB, o formato do Photoshop para documentos grandes."));
    }
    if (canvas.PaperColor() != kPaperWhite) {
        report.is_fully_representable = false;
        report.warnings.push_back(TranslateUiText("Draw::UiText", "A cor do papel não vai no PSD: as áreas sem pintura ficam transparentes."));
    }
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        if (!layer) continue;
        if (layer->IsLinework()) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': Linework vai só como pixels; os traços vetoriais não ficam editáveis."));
        }
        if (layer->Mode() == BlendMode::BinaryThreshold) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': o modo Binário (1-bit) não existe no PSD e vai como Normal."));
        }
        if (layer->HasLayerColor()) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': a Cor da Camada vai já aplicada nos pixels."));
        }
        if (layer->HasBorder() && !PsdKeepsBorderExactly(layer->Border())) {
            report.is_fully_representable = false;
            report.warnings.push_back(TranslateUiText("Draw::UiText", "Camada '") + layer->Name() + TranslateUiText("Draw::UiText", "': o contorno vai com a borda dura e a largura em pixels inteiros."));
        }
    }
    return report;
}

Status PsdWriter::SaveToFile(const std::string& filepath, const Canvas& canvas, const PsdWriteOptions& options) {
    if (!FitsPsd(canvas, options.variant)) {
        return Status::UnsupportedVersion;
    }
    AtomicFileWriter writer(filepath);
    if (!writer.IsOpen()) {
        return Status::IOError;
    }
    BigEndianWriter out(writer.Stream());
    WriteHeader(out, canvas.Width(), canvas.Height(), options);
    out.U32(0);   // dados de modo de cor: nenhum (RGB)
    WriteImageResources(out, canvas.DPI());
    if (!WritePsdLayerSection(out, canvas, options.variant, options.sixteen_bits) ||
        !WriteMergedImage(out, canvas, options) || !out.Good()) {
        writer.Abort();
        return Status::IOError;
    }
    return writer.Commit();
}

} // namespace Draw
