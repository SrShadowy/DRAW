#include "theme_storage.hpp"
#include "theme.hpp"
#include "theme_metrics_codec.hpp"
#include "theme_palette_codec.hpp"
#include "theme_schema_validation.hpp"
#include "../../core/base/logger.hpp"
#include "../common/ui_text.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace Draw {

namespace {

[[nodiscard]] QString UserDataFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

[[nodiscard]] QString ThemePathIn(const QString& folder) {
    return QDir(folder).filePath(QString::fromLatin1(kDefaultThemeFileName));
}

// Cria um arquivo de verdade: no Windows, isWritable() não olha as permissões da pasta.
[[nodiscard]] bool CanWriteIn(const QString& folder) {
    QTemporaryFile probe(QDir(folder).filePath(QStringLiteral("draw_XXXXXX.tmp")));
    return probe.open();
}

[[nodiscard]] bool ValidateMetaSection(
    const QJsonObject& root,
    QString& out_error) {
    QJsonObject meta_obj;
    bool present = false;
    if (!ThemeSchema::ReadSectionObject(root, "meta", "raiz", meta_obj, present, out_error)) {
        return false;
    }
    if (!present) {
        return true;
    }

    if (!ThemeSchema::RejectUnknownKeys(meta_obj, {"format", "version"}, "meta", out_error)) {
        return false;
    }

    if (meta_obj.contains(QStringLiteral("format"))) {
        const QJsonValue fmt_val = meta_obj.value(QStringLiteral("format"));
        if (!fmt_val.isString() || fmt_val.toString() != QLatin1String(kThemeFileFormatId)) {
            out_error = UiText::tr("Identificador 'meta.format' inválido: esperado '%1'.")
                            .arg(QLatin1String(kThemeFileFormatId));
            return false;
        }
    }

    if (meta_obj.contains(QStringLiteral("version"))) {
        int version = 0;
        if (!ThemeSchema::ReadIntField(
                meta_obj, "version", kThemeFileFormatVersion, kThemeFileFormatVersion,
                "meta", version, out_error)) {
            return false;
        }
    }

    return true;
}

[[nodiscard]] bool ReadThemeFileBytes(
    const QString& path,
    QByteArray& out_bytes,
    QString& out_error) {
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        out_error = UiText::tr("Caminho de tema não é um arquivo regular: '%1'.").arg(path);
        return false;
    }

    if (info.size() <= 0) {
        out_error = UiText::tr("Arquivo .theme está vazio.");
        return false;
    }

    if (info.size() > kMaxThemeFileBytes) {
        out_error = UiText::tr("Arquivo .theme excede o limite de %1 bytes.").arg(kMaxThemeFileBytes);
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        out_error = UiText::tr("Falha ao abrir arquivo .theme para leitura: %1").arg(file.errorString());
        return false;
    }

    out_bytes = file.readAll();
    return true;
}

QString ProgramFolder() {
    const QString asked = qEnvironmentVariable(kThemeFolderEnvVar);
    return asked.isEmpty() ? QCoreApplication::applicationDirPath() : asked;
}

} // namespace

QString ThemeLoadResult::FormattedSummary() const {
    if (ok) {
        return QStringLiteral("OK");
    }
    if (error_line > 0) {
        return UiText::tr("Linha %1, coluna %2: %3")
            .arg(error_line)
            .arg(error_column)
            .arg(error_message);
    }
    return error_message;
}

QString ThemeStorage::DefaultFilePath() {
    return FilePathToSave(ProgramFolder(), UserDataFolder());
}

QString ThemeStorage::FilePathToSave(const QString& app_dir, const QString& data_dir) {
    return ThemePathIn(data_dir.isEmpty() || CanWriteIn(app_dir) ? app_dir : data_dir);
}

QString ThemeStorage::FilePathToLoad(const QString& app_dir, const QString& data_dir) {
    const QString own = FilePathToSave(app_dir, data_dir);
    const QString beside = ThemePathIn(app_dir);
    return !QFileInfo::exists(own) && QFileInfo::exists(beside) ? beside : own;
}

QByteArray ThemeStorage::Serialize(const ThemeSpec& spec) {
    QJsonObject meta;
    meta.insert(QStringLiteral("format"), QString::fromLatin1(kThemeFileFormatId));
    meta.insert(QStringLiteral("version"), kThemeFileFormatVersion);

    QJsonObject root;
    root.insert(QStringLiteral("meta"), meta);
    root.insert(QStringLiteral("colors"), ThemeSchema::SerializePalette(spec.colors));
    root.insert(QStringLiteral("metrics"), ThemeSchema::SerializeMetrics(spec.metrics));

    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

ThemeLoadResult ThemeStorage::Parse(
    const QByteArray& bytes,
    ThemeSpec& out_spec,
    const ThemeSpec& base_spec) {
    ThemeLoadResult res;
    if (bytes.trimmed().isEmpty()) {
        res.error_message = UiText::tr("Conteúdo .theme vazio.");
        return res;
    }

    QJsonParseError json_err{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &json_err);
    if (json_err.error != QJsonParseError::NoError) {
        const auto pos = ThemeSchema::ComputeLineColumn(bytes, json_err.offset);
        res.error_line = pos.line;
        res.error_column = pos.column;
        res.error_message = UiText::tr("Erro de sintaxe JSON: %1").arg(json_err.errorString());
        return res;
    }

    if (!doc.isObject()) {
        res.error_message = UiText::tr("A raiz do arquivo .theme deve ser um objeto JSON '{ ... }'.");
        return res;
    }

    const QJsonObject root = doc.object();
    if (!ThemeSchema::RejectUnknownKeys(root, {"meta", "colors", "metrics"}, "raiz", res.error_message)) {
        return res;
    }
    if (!ValidateMetaSection(root, res.error_message)) {
        return res;
    }

    ThemeSpec candidate = base_spec;
    QJsonObject colors_obj;
    bool has_colors = false;
    if (!ThemeSchema::ReadSectionObject(root, "colors", "raiz", colors_obj, has_colors, res.error_message)) {
        return res;
    }
    if (has_colors && !ThemeSchema::DeserializePalette(colors_obj, candidate.colors, res.error_message)) {
        return res;
    }

    QJsonObject metrics_obj;
    bool has_metrics = false;
    if (!ThemeSchema::ReadSectionObject(root, "metrics", "raiz", metrics_obj, has_metrics, res.error_message)) {
        return res;
    }
    if (has_metrics && !ThemeSchema::DeserializeMetrics(metrics_obj, candidate.metrics, res.error_message)) {
        return res;
    }

    out_spec = std::move(candidate);
    res.ok = true;
    return res;
}

ThemeLoadResult ThemeStorage::LoadFromFile(
    const QString& path,
    ThemeSpec& out_spec,
    const ThemeSpec& base_spec) {
    ThemeLoadResult res;
    res.file_path = path;
    res.file_existed = QFileInfo::exists(path);

    QByteArray bytes;
    if (!ReadThemeFileBytes(path, bytes, res.error_message)) {
        return res;
    }

    ThemeLoadResult parsed = Parse(bytes, out_spec, base_spec);
    parsed.file_path = path;
    parsed.file_existed = true;
    return parsed;
}

bool ThemeStorage::SaveToFile(
    const QString& path,
    const ThemeSpec& spec,
    QString* out_error) {
    if (path.isEmpty()) {
        if (out_error) {
            *out_error = UiText::tr("Caminho de destino vazio ao salvar .theme.");
        }
        return false;
    }

    const QFileInfo info(path);
    const QDir parent_dir = info.dir();
    if (!parent_dir.exists() && !parent_dir.mkpath(QStringLiteral("."))) {
        if (out_error) {
            *out_error = UiText::tr("Não foi possível criar diretório para .theme: '%1'.")
                             .arg(parent_dir.absolutePath());
        }
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (out_error) {
            *out_error = UiText::tr("Falha ao abrir '%1' para escrita: %2")
                             .arg(path, file.errorString());
        }
        return false;
    }

    const QByteArray payload = Serialize(spec);
    if (file.write(payload) != payload.size()) {
        if (out_error) {
            *out_error = UiText::tr("Falha ao escrever dados no arquivo .theme em '%1': %2")
                             .arg(path, file.errorString());
        }
        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        if (out_error) {
            *out_error = UiText::tr("Falha ao confirmar gravação atômica de .theme em '%1': %2")
                             .arg(path, file.errorString());
        }
        return false;
    }

    return true;
}

ThemeLoadResult ThemeStorage::LoadOrCreateActive(const QString& path) {
    const QString target_path = path.isEmpty()
        ? FilePathToLoad(ProgramFolder(), UserDataFolder())
        : path;

    if (!QFileInfo::exists(target_path)) {
        ThemeLoadResult res;
        res.file_path = target_path;
        res.file_existed = false;

        QString save_error;
        if (!SaveToFile(target_path, Theme::Active(), &save_error)) {
            res.error_message = save_error;
            LOG_WARN("Theme", "Não foi possível criar arquivo .theme padrão em '{}': {}",
                     target_path.toStdString(), save_error.toStdString());
            return res;
        }

        res.ok = true;
        LOG_INFO("Theme", "Arquivo .theme padrão criado: {}",
                 target_path.toStdString());
        return res;
    }

    ThemeSpec candidate;
    const ThemeLoadResult res = LoadFromFile(target_path, candidate, Theme::Active());
    if (!res.ok) {
        LOG_ERROR("Theme", "Arquivo .theme rejeitado em '{}': {}. Tema padrão preservado.",
                  target_path.toStdString(), res.FormattedSummary().toStdString());
        return res;
    }

    Theme::SetActive(candidate);
    LOG_INFO("Theme", "Tema personalizado carregado de '{}'", target_path.toStdString());
    return res;
}

bool ThemeStorage::SaveActiveToFile(
    const QString& path,
    QString* out_error) {
    const QString target_path = path.isEmpty() ? DefaultFilePath() : path;
    return SaveToFile(target_path, Theme::Active(), out_error);
}

bool SameTheme(const ThemeSpec& a, const ThemeSpec& b) {
    return ThemeStorage::Serialize(a) == ThemeStorage::Serialize(b);
}

} // namespace Draw
