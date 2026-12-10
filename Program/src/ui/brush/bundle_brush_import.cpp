#include "bundle_brush_import.hpp"
#include "../../io/gbr_reader.hpp"
#include "../../io/zip_reader.hpp"
#include "kpp_brush_import.hpp"
#include <QFileInfo>
#include <QSet>
#include <cstring>

namespace Draw {
namespace {

const char* const kBundleMimeType = "application/x-krita-resourcebundle";
const char* const kMimeTypeEntry = "mimetype";
const char* const kPresetFolder = "paintoppresets/";
const char* const kBrushFolder = "brushes/";

QByteArray ToQBytes(const std::vector<uint8_t>& bytes) {
    return QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size()));
}

bool StartsWith(const std::string& text, const char* prefix) {
    return text.rfind(prefix, 0) == 0;
}

QString BaseName(const ZipEntry& entry) {
    return QFileInfo(QString::fromStdString(entry.name)).fileName();
}

// Ponta solta (sem preset que a use): mesmo caminho de importar o arquivo direto.
bool DecodeLooseTip(const QString& file_name, const std::vector<uint8_t>& bytes, ImportedTip& tip,
                    QString& error) {
    const QString suffix = QFileInfo(file_name).suffix().toLower();
    if (suffix == "gbr" || suffix == "gih") {
        return DecodeGimpBrush(bytes.data(), bytes.size(), suffix == "gih", tip, error);
    }
    if (suffix == "png") {
        tip.image = QImage::fromData(ToQBytes(bytes), "PNG");
        tip.name = QFileInfo(file_name).completeBaseName().toStdString();
        error = tip.image.isNull() ? QStringLiteral("PNG corrompido.") : QString();
        return !tip.image.isNull();
    }
    error = QStringLiteral("ponta .%1 não suportada").arg(suffix);
    return false;
}

void NoteFailure(BrushImportReport& report, const QString& what, const QString& error) {
    ++report.skipped_invalid;
    if (report.error.isEmpty()) {
        report.error = QStringLiteral("%1: %2").arg(what, error);
    }
}

// Arquivo dentro de brushes/ (entradas de pasta, terminadas em "/", não são pontas).
bool IsTipEntry(const ZipEntry& entry) {
    return StartsWith(entry.name, kBrushFolder) && entry.name.size() > std::strlen(kBrushFolder) &&
           entry.name.back() != '/';
}

bool IsPresetEntry(const ZipEntry& entry) {
    return StartsWith(entry.name, kPresetFolder) &&
           QFileInfo(QString::fromStdString(entry.name)).suffix().compare("kpp", Qt::CaseInsensitive) == 0;
}

// Busca de ponta por nome em brushes/ do zip; anota quais foram usadas por algum preset.
KppTipLookup BundleTipLookup(const ZipArchive& zip, QSet<QString>& used_tips) {
    return [&zip, &used_tips](const QString& file_name) -> QByteArray {
        for (const ZipEntry& entry : zip.Entries()) {
            if (!IsTipEntry(entry) || BaseName(entry).compare(file_name, Qt::CaseInsensitive) != 0) continue;
            std::vector<uint8_t> data;
            std::string ignored;
            if (!zip.Extract(entry, data, ignored)) return {};
            used_tips.insert(BaseName(entry).toLower());
            return ToQBytes(data);
        }
        return {};
    };
}

void CollectPresets(const ZipArchive& zip, const KppTipLookup& lookup, std::vector<ImportedTip>& tips,
                    BrushImportReport& report) {
    for (const ZipEntry& entry : zip.Entries()) {
        if (!IsPresetEntry(entry)) continue;
        std::vector<uint8_t> data;
        std::string error;
        ImportedTip tip;
        QString parse_error;
        if (!zip.Extract(entry, data, error)) {
            NoteFailure(report, BaseName(entry), QString::fromStdString(error));
        } else if (!ParseKppPreset(ToQBytes(data), lookup, tip, parse_error)) {
            NoteFailure(report, BaseName(entry), parse_error);
        } else {
            tips.push_back(std::move(tip));
        }
    }
}

void CollectLooseTips(const ZipArchive& zip, const QSet<QString>& used_tips, std::vector<ImportedTip>& tips,
                      BrushImportReport& report) {
    for (const ZipEntry& entry : zip.Entries()) {
        if (!IsTipEntry(entry) || used_tips.contains(BaseName(entry).toLower())) continue;
        std::vector<uint8_t> data;
        std::string error;
        ImportedTip tip;
        QString tip_error;
        if (!zip.Extract(entry, data, error)) {
            NoteFailure(report, BaseName(entry), QString::fromStdString(error));
            continue;
        }
        if (!DecodeLooseTip(BaseName(entry), data, tip, tip_error)) {
            NoteFailure(report, BaseName(entry), tip_error);
            continue;
        }
        if (tip.name.empty()) {
            tip.name = QFileInfo(BaseName(entry)).completeBaseName().toStdString();
        }
        tips.push_back(std::move(tip));
    }
}

bool IsKritaBundle(const ZipArchive& zip) {
    const ZipEntry* mime = zip.Find(kMimeTypeEntry);
    if (!mime) return true;   // sem "mimetype": aceita pelo conteúdo
    std::vector<uint8_t> text;
    std::string error;
    return zip.Extract(*mime, text, error) && std::string(text.begin(), text.end()) == kBundleMimeType;
}

} // namespace

BrushImportReport BuildBundlePresets(const QString& bundle_path, const QString& tips_dir) {
    BrushImportReport report;
    std::vector<uint8_t> bytes;
    std::string error;
    ZipArchive zip;
    if (!ReadBinaryFile(bundle_path.toStdString(), kBundleMaxFileBytes, bytes, error) ||
        !zip.Load(std::move(bytes), error)) {
        report.error = QString::fromStdString(error);
        return report;
    }
    if (!IsKritaBundle(zip)) {
        report.error = QStringLiteral("Não é um pacote de recursos do Krita (.bundle).");
        return report;
    }
    // Presets primeiro (anotam as pontas que usam); depois as pontas que sobraram.
    QSet<QString> used_tips;
    std::vector<ImportedTip> tips;
    CollectPresets(zip, BundleTipLookup(zip, used_tips), tips, report);
    CollectLooseTips(zip, used_tips, tips, report);
    if (tips.empty() && report.error.isEmpty()) {
        report.error = QStringLiteral("O .bundle não tem presets nem pontas de pincel.");
    }
    AppendTipPresets(tips, bundle_path, tips_dir, report);
    return report;
}

} // namespace Draw
