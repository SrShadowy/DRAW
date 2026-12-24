#include "brush_import.hpp"
#include "../../io/gbr_reader.hpp"
#include "../../io/brush_file.hpp"
#include "../../io/brush_pack.hpp"
#include "abr_brush_import.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "brush_texture_qt.hpp"
#include "bundle_brush_import.hpp"
#include "kpp_brush_import.hpp"
#include "../common/ui_text.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

namespace Draw {
namespace {

constexpr int kNameIndexDigits = 3;   // "<arquivo> 001", como o GIMP
constexpr int kDecimalBase = 10;
constexpr uint8_t kFullInk = 255;
constexpr int kMinImportedSizePx = 1;
constexpr double kNoVariation = 0;
constexpr double kFullVariation = 1;
const char* const kImportedCategory = "Custom";
// Nome que o GIMP põe em todo .gih novo: não diz nada, então vale o nome do arquivo.
const char* const kGimpDefaultPipeName = "GIMP Brush Pipe";

QString IndexText(int index) {
    return QString("%1").arg(index, kNameIndexDigits, kDecimalBase, QChar('0'));
}

// Só o que é seguro em nome de arquivo em qualquer sistema.
QString FileSafeStem(const QString& source_path) {
    static const QRegularExpression unsafe(QStringLiteral("[^A-Za-z0-9_-]"));
    QString stem = QFileInfo(source_path).completeBaseName();
    stem.replace(unsafe, QStringLiteral("_"));
    return stem.isEmpty() ? QStringLiteral("brush") : stem;
}

double SpacingFraction(const std::optional<double>& spacing) {
    const double fraction = spacing.value_or(static_cast<double>(kImportDefaultSpacingPercent) / kPercentScale);
    const double low = static_cast<double>(kImportMinSpacingPercent) / kPercentScale;
    const double high = static_cast<double>(kImportMaxSpacingPercent) / kPercentScale;
    return std::clamp(fraction, low, high);
}

double SizeOf(const ImportedTip& tip, double fallback) {
    double size = fallback;
    if (tip.size_px) {
        size = *tip.size_px;
    } else if (!tip.image.isNull()) {
        size = std::max(tip.image.width(), tip.image.height());
    }
    return std::clamp(size, static_cast<double>(kMinImportedSizePx), static_cast<double>(kImportMaxBrushSizePx));
}

QImage RgbaToImage(const GbrBrush& brush) {
    const QImage view(brush.pixels.data(), brush.width, brush.height, brush.width * kGbrRgbaBytes,
                      QImage::Format_RGBA8888);
    return view.copy();
}

QImage GimpBrushImage(const GbrBrush& brush) {
    if (brush.bytes_per_pixel == kGbrGrayBytes) {
        return CoverageToGrayImage(brush.width, brush.height, brush.pixels.data());
    }
    return RgbaToImage(brush);
}

void ApplyVariation(const ImportedVariation& v, BrushParams& params) {
    params.scatter = std::clamp(v.scatter, kNoVariation, static_cast<double>(kMaxScatterDiameters));
    params.dab_count = std::clamp(v.dab_count, 1, kMaxDabCount);
    params.size_jitter = std::clamp(v.size_jitter, kNoVariation, kFullVariation);
    params.opacity_jitter = std::clamp(v.opacity_jitter, kNoVariation, kFullVariation);
    params.rotation_jitter_deg =
        std::clamp(v.rotation_jitter_deg, kNoVariation, static_cast<double>(kMaxRotationJitterDeg));
    params.airbrush = v.airbrush;
    params.airbrush_rate = std::clamp(v.airbrush_rate, kNoVariation, static_cast<double>(kMaxAirbrushRate));
}

void ApplySketchAndPressure(const ImportedTip& tip, BrushParams& params) {
    params.sketch = tip.sketch.enabled;
    params.sketch_line_width = std::clamp(tip.sketch.line_width, kFullVariation,
                                          static_cast<double>(kMaxSketchLineWidthPx));
    params.sketch_offset = std::clamp(tip.sketch.offset, kNoVariation, kFullVariation);
    params.sketch_density = std::clamp(tip.sketch.density, kNoVariation, kFullVariation);
    params.sketch_magnetify = tip.sketch.magnetify;
    params.sketch_link_previous = tip.sketch.link_previous;
    if (tip.min_size_ratio) {
        params.min_size_ratio = std::clamp(*tip.min_size_ratio, kNoVariation, kFullVariation);
    }
    if (tip.min_density_ratio) {
        params.min_density_ratio = std::clamp(*tip.min_density_ratio, kNoVariation, kFullVariation);
    }
}

// F19: a textura vira máscara (mesmo formato cinza das pontas). F21i: só em memória; o pincel a guarda
// no próprio .drawbrush (nada de PNG em textures/).
void AdoptTexture(const ImportedTexture& texture, const std::string& name, BrushPreset& preset) {
    if (texture.image.isNull()) {
        return;
    }
    preset.params.texture = BrushTipFromQImage(texture.image, name, kMaxTextureDimension);
    preset.params.texture_mode = texture.mode;
    preset.params.texture_strength = std::clamp(texture.strength, kNoVariation, kFullVariation);
    preset.params.texture_min_strength_ratio = std::clamp(texture.min_strength_ratio, kNoVariation, kFullVariation);
}

// A ponta e, num .gih, os quadros, direto da imagem (F21i: sem PNG em tips/).
void AdoptTipImages(const ImportedTip& tip, const std::string& name, BrushPreset& preset) {
    preset.params.custom_tip = BrushTipFromQImage(tip.image, name);
    if (tip.extra_frames.empty()) {
        return;
    }
    preset.params.tip_frames.push_back(preset.params.custom_tip);
    for (const QImage& frame : tip.extra_frames) {
        if (BrushTipPtr adopted = BrushTipFromQImage(frame, name)) {
            preset.params.tip_frames.push_back(std::move(adopted));
        }
    }
}

BrushImportReport BuildGimpBrushPresets(const QString& path, bool is_pipe) {
    BrushImportReport report;
    std::vector<uint8_t> bytes;
    std::string error;
    if (!ReadBinaryFile(path.toStdString(), kGbrMaxFileBytes, bytes, error)) {
        report.error = QString::fromStdString(error);
        return report;
    }
    ImportedTip tip;
    QString decode_error;
    if (!DecodeGimpBrush(bytes.data(), bytes.size(), is_pipe, tip, decode_error)) {
        report.error = decode_error;
        return report;
    }
    report.error = decode_error;   // aviso de .gih incompleto, se houver
    AppendTipPresets({tip}, path, report);
    return report;
}

// F21c: um pincel lido de .drawbrush/.drawbrushes vira preset novo. As máscaras já vêm no arquivo e
// ficam só no preset (F21i: o armazenamento as guarda; nada de PNG em tips/ ou textures/).
void AdoptDrawBrushPreset(BrushPreset preset, const QString& base, BrushImportReport& report) {
    // Importar cria um pincel novo: id próprio (o do arquivo pode colidir com um embutido ou já
    // existir, ex.: ao reimportar o .drawbrush de um pincel embutido).
    preset.id = ("import_" + base).toStdString();
    preset.tip_image_path.clear();
    preset.tip_frame_paths.clear();
    preset.texture_path.clear();
    preset.is_builtin = false;
    report.presets.push_back(std::move(preset));
}

BrushImportReport BuildDrawBrushPreset(const QString& path) {
    BrushImportReport report;
    BrushPreset preset;
    if (!LoadBrushFile(path.toStdString(), preset)) {
        report.error = UiText::tr("Arquivo .drawbrush inválido ou corrompido.");
        return report;
    }
    if (preset.name.empty()) {
        preset.name = FileSafeStem(path).toStdString();
    }
    const QString base = QString("%1_%2").arg(FileSafeStem(path)).arg(QDateTime::currentMSecsSinceEpoch());
    AdoptDrawBrushPreset(std::move(preset), base, report);
    report.ok = true;
    return report;
}

// F21i: pacote .drawbrushes, cada entrada como um .drawbrush (id novo, máscaras no preset).
BrushImportReport BuildDrawBrushPackPresets(const QString& path) {
    BrushImportReport report;
    BrushPackReadResult pack = LoadBrushPack(path.toStdString());
    if (!pack.ok) {
        report.error = UiText::tr("Pacote .drawbrushes inválido ou corrompido.");
        return report;
    }
    report.skipped_invalid = pack.skipped_invalid;
    report.gradients = std::move(pack.gradients);
    const QString stamp = QString::number(QDateTime::currentMSecsSinceEpoch());
    for (std::size_t i = 0; i < pack.presets.size(); ++i) {
        BrushPreset& preset = pack.presets[i];
        if (preset.name.empty()) {
            preset.name = QString("%1 %2").arg(FileSafeStem(path)).arg(i + 1).toStdString();
        }
        const QString base = QString("%1_%2_%3").arg(FileSafeStem(path), stamp).arg(i + 1);
        AdoptDrawBrushPreset(std::move(preset), base, report);
    }
    report.ok = !report.presets.empty();
    return report;
}

} // namespace

QString BrushImportFileFilter() {
    return UiText::tr("Pincéis (*.drawbrush *.drawbrushes *.abr *.gbr *.gih *.kpp *.bundle);;"
        "DRAW (*.drawbrush *.drawbrushes);;"
        "Photoshop (*.abr);;GIMP / Krita (*.gbr *.gih);;Krita (*.kpp *.bundle);;Todos os Arquivos (*.*)");
}

BrushImportReport ImportBrushFile(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == "drawbrush") {
        return BuildDrawBrushPreset(path);
    }
    if (suffix == "drawbrushes") {
        return BuildDrawBrushPackPresets(path);
    }
    if (suffix == "abr") {
        return BuildAbrPresets(path);
    }
    if (suffix == "gbr" || suffix == "gih") {
        return BuildGimpBrushPresets(path, suffix == "gih");
    }
    if (suffix == "kpp") {
        return BuildKppPresets(path);
    }
    if (suffix == "bundle") {
        return BuildBundlePresets(path);
    }
    BrushImportReport report;
    report.error = UiText::tr("Formato não suportado: .%1 (aceitos: .drawbrush, .drawbrushes, .abr, .gbr, .gih, .kpp, .bundle).").arg(suffix);
    return report;
}

bool DecodeGimpBrush(const uint8_t* data, std::size_t size, bool is_pipe, ImportedTip& out, QString& error) {
    const GbrReadResult read = is_pipe ? ReadGih(data, size) : ReadGbr(data, size);
    error = QString::fromStdString(read.error);
    if (!read.ok) {
        return false;
    }
    const GbrBrush& first = read.brushes.front();
    out.name = is_pipe ? read.pipe_name : first.name;
    if (is_pipe && out.name == kGimpDefaultPipeName) {
        out.name.clear();
    }
    out.image = GimpBrushImage(first);
    out.spacing = static_cast<double>(first.spacing_percent) / kPercentScale;
    const std::size_t frames = std::min(read.brushes.size(), kMaxImportedTipFrames);
    for (std::size_t i = 1; i < frames; ++i) {
        out.extra_frames.push_back(GimpBrushImage(read.brushes[i]));
    }
    return true;
}

QImage CoverageToGrayImage(int width, int height, const uint8_t* coverage) {
    QImage image(width, height, QImage::Format_Grayscale8);
    const auto row = static_cast<std::size_t>(width);
    for (int y = 0; y < height; ++y) {
        uchar* line = image.scanLine(y);
        const uint8_t* src = coverage + static_cast<std::size_t>(y) * row;
        for (std::size_t x = 0; x < row; ++x) {
            line[x] = static_cast<uchar>(kFullInk - src[x]);
        }
    }
    return image;
}

void AppendTipPresets(const std::vector<ImportedTip>& tips, const QString& source_path, BrushImportReport& report) {
    const QString display_stem = QFileInfo(source_path).completeBaseName();
    const QString stamp = QString::number(QDateTime::currentMSecsSinceEpoch());
    const QString file_prefix = FileSafeStem(source_path) + "_" + stamp + "_";
    const QString id_prefix = "import_" + stamp + "_";

    for (std::size_t i = 0; i < tips.size(); ++i) {
        const ImportedTip& tip = tips[i];
        const int index = static_cast<int>(i) + 1;
        BrushPreset preset;
        preset.id = (id_prefix + IndexText(index)).toStdString();
        preset.name = tip.name.empty() ? (display_stem + " " + IndexText(index)).toStdString() : tip.name;
        preset.category = kImportedCategory;
        preset.params.name = preset.name;
        preset.params.size = SizeOf(tip, preset.params.size);
        preset.params.spacing = SpacingFraction(tip.spacing);
        ApplyVariation(tip.variation, preset.params);
        ApplySketchAndPressure(tip, preset.params);
        const std::string mask_name = (file_prefix + IndexText(index)).toStdString();
        if (!tip.image.isNull()) {
            AdoptTipImages(tip, mask_name, preset);
        }
        AdoptTexture(tip.texture, mask_name, preset);
        report.presets.push_back(std::move(preset));
    }
    report.ok = !report.presets.empty();
}

} // namespace Draw
