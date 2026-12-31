#include "interface_file.hpp"

#include "../common/ui_text.hpp"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

namespace Draw::Zones {

namespace {

constexpr char kFormat[] = "draw-interface";
constexpr int kVersion = 1;
constexpr qint64 kMaxFileBytes = 1024 * 1024;
constexpr int kMaxPiecesPerZone = 40;
constexpr int kMinPercent = 0;
constexpr int kMaxPercent = 200;
constexpr int kMinFontPercent = 80;
constexpr int kMaxFontPercent = 130;

constexpr std::array<const char*, kZoneCount> kZoneKeys{
    "topo1", "topo2", "topo3", "esquerda1", "esquerda2", "direita2", "direita1", "base", "flutuante"};
constexpr std::array<const char*, kModeCount> kModeKeys{"fixa", "some", "borda", "flutua"};

void SetError(QString* error, const QString& text) {
    if (error) {
        *error = text;
    }
}

QJsonObject ZoneToJson(const ZoneSpec& zone) {
    return {
        {"ligada", zone.on},
        {"modo", QLatin1String(kModeKeys[static_cast<size_t>(zone.mode)])},
        {"tamanho", zone.size},
        {"so_no_meio", zone.center_only},
        {"pecas", QJsonArray::fromStringList(zone.pieces)},
    };
}

ZoneMode ModeFromKey(const QString& key, ZoneMode fallback) {
    for (size_t i = 0; i < kModeKeys.size(); ++i) {
        if (key == QLatin1String(kModeKeys[i])) {
            return static_cast<ZoneMode>(i);
        }
    }
    return fallback;
}

QStringList PiecesFromJson(const QJsonArray& array, QSet<QString>& used) {
    QStringList pieces;
    for (const QJsonValue& value : array) {
        const QString id = value.toString();
        if (!FindPiece(id) || used.contains(id) || pieces.size() >= kMaxPiecesPerZone) {
            continue;
        }
        used.insert(id);
        pieces << id;
    }
    return pieces;
}

ZoneSpec ZoneFromJson(ZoneId id, const QJsonObject& object, const ZoneSpec& base, QSet<QString>& used) {
    const bool horizontal = IsHorizontal(id);
    ZoneSpec zone;
    zone.on = object["ligada"].toBool();
    zone.mode = ModeFromKey(object["modo"].toString(), base.mode);
    zone.size = qBound(horizontal ? kMinBarPx : kMinColumnPx, object["tamanho"].toInt(base.size),
                       horizontal ? kMaxBarPx : kMaxColumnPx);
    zone.center_only = object["so_no_meio"].toBool();
    zone.pieces = PiecesFromJson(object["pecas"].toArray(), used);
    return zone;
}

} // namespace

QByteArray ToJson(const InterfaceSpec& spec) {
    QJsonObject zones;
    for (size_t i = 0; i < kZoneKeys.size(); ++i) {
        zones[QLatin1String(kZoneKeys[i])] = ZoneToJson(spec.zones[i]);
    }
    const QJsonObject theme{
        {"base", spec.theme.preset},
        {"destaque", spec.theme.accent},
        {"fundo", spec.theme.background},
        {"cantos", spec.theme.radius_percent},
        {"letra", spec.theme.font_percent},
        {"completo", QString::fromUtf8(spec.theme.custom)},
    };
    const QJsonObject root{
        {"formato", QLatin1String(kFormat)},
        {"versao", kVersion},
        {"nome", spec.name},
        {"feita_de", spec.based_on},
        {"nomes_nas_ferramentas", spec.tool_names},
        {"esconder_pintando", spec.hide_while_painting},
        {"distancia_da_borda", spec.edge_px},
        {"zonas", zones},
        {"tema", theme},
    };
    return QJsonDocument(root).toJson();
}

std::optional<InterfaceSpec> FromJson(const QByteArray& bytes, QString* error) {
    QJsonParseError parse;
    const QJsonObject root = QJsonDocument::fromJson(bytes, &parse).object();
    if (parse.error != QJsonParseError::NoError) {
        SetError(error, UiText::tr("O arquivo não é um JSON válido: %1").arg(parse.errorString()));
        return std::nullopt;
    }
    if (root["formato"].toString() != QLatin1String(kFormat) || root["versao"].toInt() > kVersion) {
        SetError(error, UiText::tr("O arquivo não é uma interface do DRAW que esta versão entenda."));
        return std::nullopt;
    }
    InterfaceSpec spec = FactoryInterfaces().front();   // só para os tamanhos padrão das zonas
    spec.factory_key.clear();
    spec.name = root["nome"].toString().trimmed();
    if (spec.name.isEmpty()) {
        spec.name = UiText::tr("Sem nome");
    }
    spec.based_on = root["feita_de"].toString();
    spec.tool_names = root["nomes_nas_ferramentas"].toBool(true);
    spec.hide_while_painting = root["esconder_pintando"].toBool();
    spec.edge_px = qBound(kMinEdgePx, root["distancia_da_borda"].toInt(kDefaultEdgePx), kMaxEdgePx);
    const QJsonObject zones = root["zonas"].toObject();
    QSet<QString> used;
    for (const ZoneId id : kAllZones) {
        const auto index = static_cast<size_t>(id);
        spec.zones[index] = ZoneFromJson(id, zones[QLatin1String(kZoneKeys[index])].toObject(),
                                         spec.zones[index], used);
    }
    const QJsonObject theme = root["tema"].toObject();
    spec.theme.preset = theme["base"].toString(QStringLiteral("grafite"));
    spec.theme.accent = theme["destaque"].toString();
    spec.theme.background = theme["fundo"].toString();
    spec.theme.radius_percent = qBound(kMinPercent, theme["cantos"].toInt(100), kMaxPercent);
    spec.theme.font_percent = qBound(kMinFontPercent, theme["letra"].toInt(100), kMaxFontPercent);
    spec.theme.custom = theme["completo"].toString().toUtf8();
    return spec;
}

bool SaveInterface(const QString& path, const InterfaceSpec& spec, QString* error) {
    QSaveFile file(path);
    const QByteArray bytes = ToJson(spec);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        SetError(error, UiText::tr("Não deu para gravar %1: %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

std::optional<InterfaceSpec> LoadInterface(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        SetError(error, UiText::tr("Não deu para abrir %1: %2").arg(path, file.errorString()));
        return std::nullopt;
    }
    if (file.size() > kMaxFileBytes) {
        SetError(error, UiText::tr("%1 é grande demais para ser uma interface.").arg(path));
        return std::nullopt;
    }
    return FromJson(file.readAll(), error);
}

QString InterfacesFolder() {
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    const QString folder = data.filePath(QStringLiteral("interfaces"));
    QDir().mkpath(folder);
    return folder;
}

QString PathFor(const QString& name) {
    // O nome é livre; no disco ele vai escapado, para "a/b" não virar pasta.
    const QString safe = QString::fromLatin1(QUrl::toPercentEncoding(name, " ", "."));
    return QDir(InterfacesFolder()).filePath(safe + QLatin1String(kInterfaceSuffix));
}

std::vector<InterfaceSpec> LoadSaved() {
    std::vector<InterfaceSpec> saved;
    const QDir folder(InterfacesFolder());
    for (const QString& file : folder.entryList({QStringLiteral("*") + QLatin1String(kInterfaceSuffix)}, QDir::Files)) {
        if (std::optional<InterfaceSpec> spec = LoadInterface(folder.filePath(file))) {
            saved.push_back(*std::move(spec));
        }
    }
    return saved;
}

QString CurrentPath() {
    return QDir(InterfacesFolder()).filePath(QStringLiteral("em_uso.json"));
}

} // namespace Draw::Zones
