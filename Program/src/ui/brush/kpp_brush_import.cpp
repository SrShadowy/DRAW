#include "kpp_brush_import.hpp"
#include "../../io/abr_reader.hpp"
#include "kpp_dynamics.hpp"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QXmlStreamReader>
#include <algorithm>
#include <vector>

namespace Draw {
namespace {

struct KppResource {
    QString filename;
    QString md5;
    QByteArray data;
};

struct KppPreset {
    QString name;
    QString brush_definition;          // XML interno: <Brush type=... filename=... spacing=...>
    QHash<QString, QString> params;    // todos os <param name>, para as dinâmicas (F17)
    std::vector<KppResource> resources;
};

struct KppBrush {
    QString type;                      // auto_brush, gbr_brush, png_brush, abr_brush, svg_brush...
    QString filename;
    QString md5;
    QString abr_name;                  // abr_brush: qual amostra do .abr
    std::optional<double> spacing;
    std::optional<double> scale;
    std::optional<double> diameter;    // auto_brush (MaskGenerator)
};

std::optional<double> DoubleAttr(const QXmlStreamAttributes& attrs, const char* name) {
    bool ok = false;
    const double value = attrs.value(QLatin1String(name)).toDouble(&ok);
    return ok && value > 0 ? std::optional<double>(value) : std::nullopt;
}

bool ParsePresetXml(const QString& xml, KppPreset& out) {
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) continue;
        const QStringView tag = reader.name();
        if (tag == u"Preset") {
            // O Krita grava o nome com "_" no lugar dos espaços ("v)_Sketching-1_Chrome_Thin");
            // o arquivo e a lista do Krita mostram com espaços.
            out.name = reader.attributes().value("name").toString().replace(u'_', u' ');
        } else if (tag == u"resource") {
            KppResource res;
            res.filename = reader.attributes().value("filename").toString();
            res.md5 = reader.attributes().value("md5sum").toString();
            res.data = QByteArray::fromBase64(reader.readElementText().toLatin1());
            out.resources.push_back(std::move(res));
        } else if (tag == u"param") {
            const QString name = reader.attributes().value("name").toString();
            out.params.insert(name, reader.readElementText());
        }
    }
    out.brush_definition = out.params.value(QStringLiteral("brush_definition"));
    return !reader.hasError() || !out.brush_definition.isEmpty();
}

bool ParseBrushDefinition(const QString& xml, KppBrush& out) {
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) continue;
        const QXmlStreamAttributes attrs = reader.attributes();
        if (reader.name() == u"Brush") {
            out.type = attrs.value("type").toString();
            out.filename = attrs.value("filename").toString();
            out.md5 = attrs.value("md5sum").toString();
            out.abr_name = attrs.value("name").toString();
            out.spacing = DoubleAttr(attrs, "spacing");
            out.scale = DoubleAttr(attrs, "scale");
        } else if (reader.name() == u"MaskGenerator") {
            // No formato antigo do Krita o diâmetro se chamava "radius".
            out.diameter = attrs.hasAttribute("radius") ? DoubleAttr(attrs, "radius")
                                                        : DoubleAttr(attrs, "diameter");
        }
    }
    return !out.type.isEmpty();
}

// Recurso embutido (por nome de arquivo ou md5) ou, no formato antigo, pela busca externa.
QByteArray FindTipBytes(const KppPreset& preset, const KppBrush& brush, const KppTipLookup& lookup) {
    for (const KppResource& res : preset.resources) {
        const bool same_file = !brush.filename.isEmpty() &&
                               res.filename.compare(brush.filename, Qt::CaseInsensitive) == 0;
        const bool same_md5 = !brush.md5.isEmpty() && res.md5 == brush.md5;
        if ((same_file || same_md5) && !res.data.isEmpty()) {
            return res.data;
        }
    }
    if (!lookup || brush.filename.isEmpty()) {
        return {};
    }
    return lookup(QFileInfo(brush.filename).fileName());   // só o nome: o XML não escolhe a pasta
}

bool DecodeAbrTip(const QByteArray& bytes, const QString& wanted, ImportedTip& out, QString& error) {
    const AbrReadResult read = ReadAbr(reinterpret_cast<const uint8_t*>(bytes.constData()),
                                       static_cast<std::size_t>(bytes.size()));
    if (!read.ok) {
        error = QString::fromStdString(read.error);
        return false;
    }
    const AbrTip* chosen = &read.tips.front();
    for (const AbrTip& tip : read.tips) {
        if (QString::fromStdString(tip.name) == wanted) chosen = &tip;
    }
    out.image = CoverageToGrayImage(chosen->width, chosen->height, chosen->mask.data());
    return true;
}

bool DecodeTipImage(const QByteArray& bytes, const KppBrush& brush, ImportedTip& out, QString& error) {
    const QString suffix = QFileInfo(brush.filename).suffix().toLower();
    if (brush.type == u"abr_brush" || suffix == u"abr") {
        return DecodeAbrTip(bytes, brush.abr_name, out, error);
    }
    if (suffix == u"gbr" || suffix == u"gih") {
        ImportedTip decoded;
        const auto* data = reinterpret_cast<const uint8_t*>(bytes.constData());
        if (!DecodeGimpBrush(data, static_cast<std::size_t>(bytes.size()), suffix == u"gih", decoded, error)) {
            return false;
        }
        out.image = decoded.image;
        out.extra_frames = decoded.extra_frames;
        return true;
    }
    if (suffix == u"png") {
        out.image = QImage::fromData(bytes, "PNG");
        error = out.image.isNull() ? QStringLiteral("A ponta PNG embutida está corrompida.") : QString();
        return !out.image.isNull();
    }
    error = QStringLiteral("Ponta do tipo .%1 ainda não é suportada.").arg(suffix);
    return false;
}

// F17: tamanho/opacidade/rotação aleatórios, espalhamento e spray do Krita -> variação de carimbo.
void ApplyDynamics(const KppPreset& preset, ImportedTip& out) {
    const double size_px = out.size_px.value_or(std::max(out.image.width(), out.image.height()));
    const KritaDynamics dynamics = MapKritaDynamics(preset.params, size_px);
    out.variation = dynamics.variation;
    if (dynamics.spacing) {
        out.spacing = dynamics.spacing;
    }
    out.sketch = dynamics.sketch;
    out.texture = dynamics.texture;
    out.size_px = size_px * dynamics.size_scale;
    out.min_size_ratio = dynamics.min_size_ratio;
    out.min_density_ratio = dynamics.min_density_ratio;
}

} // namespace

KppTipLookup KppDiskTipLookup(const QString& kpp_dir) {
    return [kpp_dir](const QString& file_name) -> QByteArray {
        for (const QString& candidate : {QDir(kpp_dir).filePath(file_name),
                                         QDir(kpp_dir).filePath("../brushes/" + file_name)}) {
            QFile file(candidate);
            if (file.size() <= kKppMaxFileBytes && file.open(QIODevice::ReadOnly)) {
                return file.readAll();
            }
        }
        return {};
    };
}

bool ParseKppPreset(const QByteArray& file_bytes, const KppTipLookup& lookup, ImportedTip& out,
                    QString& error) {
    QBuffer buffer;
    buffer.setData(file_bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader png(&buffer, "PNG");
    const QString preset_xml = png.text(QStringLiteral("preset"));
    KppPreset preset;
    KppBrush brush;
    if (preset_xml.isEmpty() || !ParsePresetXml(preset_xml, preset)) {
        error = QStringLiteral("Não é um preset do Krita (.kpp): falta o XML do preset.");
        return false;
    }
    if (preset.brush_definition.isEmpty() || !ParseBrushDefinition(preset.brush_definition, brush)) {
        error = QStringLiteral("O preset não tem ponta de pincel (brush_definition).");
        return false;
    }
    out.name = preset.name.toStdString();
    out.spacing = brush.spacing;
    if (brush.type == u"auto_brush") {
        out.size_px = brush.diameter;   // ponta paramétrica: vira a ponta redonda do DRAW
        ApplyDynamics(preset, out);
        return true;
    }
    const QByteArray tip_bytes = FindTipBytes(preset, brush, lookup);
    if (tip_bytes.isEmpty()) {
        error = QStringLiteral("A ponta \"%1\" não está embutida no preset nem ao lado dele.")
                    .arg(brush.filename);
        return false;
    }
    if (!DecodeTipImage(tip_bytes, brush, out, error)) {
        return false;
    }
    if (brush.scale) {
        out.size_px = std::max(out.image.width(), out.image.height()) * *brush.scale;
    }
    ApplyDynamics(preset, out);
    return true;
}

BrushImportReport BuildKppPresets(const QString& kpp_path, const QString& tips_dir) {
    BrushImportReport report;
    QFile file(kpp_path);
    if (file.size() > kKppMaxFileBytes || !file.open(QIODevice::ReadOnly)) {
        report.error = QStringLiteral("Não foi possível abrir o preset (ou ele passa de 64 MiB).");
        return report;
    }
    ImportedTip tip;
    QString error;
    if (!ParseKppPreset(file.readAll(), KppDiskTipLookup(QFileInfo(kpp_path).absolutePath()), tip, error)) {
        report.error = error;
        report.skipped_invalid = 1;
        return report;
    }
    AppendTipPresets({tip}, kpp_path, tips_dir, report);
    return report;
}

} // namespace Draw
