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
// Sobe quando uma interface de fábrica ganha peças que as cópias dela também devem ganhar.
constexpr int kRevision = 2;
constexpr qint64 kMaxFileBytes = 1024 * 1024;
constexpr int kMaxPiecesPerZone = 40;
constexpr int kMinFloatingPx = 120;
constexpr int kMaxScreenPx = 16384;   // nenhuma tela passa disso; segura número estragado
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
        {"altura", zone.height},
        {"presa", zone.pinned},
        {"presa_no_imersivo", zone.pinned_in_immersive},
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
    const int height = object["altura"].toInt();
    zone.height = height > 0 ? qBound(kMinLooseColumnHeightPx, height, kMaxScreenPx) : 0;
    zone.pinned = object["presa"].toBool();
    zone.pinned_in_immersive = object["presa_no_imersivo"].toBool();
    zone.center_only = object["so_no_meio"].toBool();
    zone.pieces = PiecesFromJson(object["pecas"].toArray(), used);
    return zone;
}

QJsonArray FloatingToJson(const std::vector<FloatingGroup>& floating) {
    QJsonArray all;
    for (const FloatingGroup& group : floating) {
        all.append(QJsonObject{{"pecas", QJsonArray::fromStringList(group.pieces)},
                               {"x", group.rect.x()},
                               {"y", group.rect.y()},
                               {"largura", group.rect.width()},
                               {"altura", group.rect.height()},
                               {"janela", group.own_window}});
    }
    return all;
}

std::vector<FloatingGroup> FloatingFromJson(const QJsonArray& array, QSet<QString>& used) {
    std::vector<FloatingGroup> all;
    for (const QJsonValue& value : array) {
        const QJsonObject object = value.toObject();
        FloatingGroup group;
        group.pieces = PiecesFromJson(object["pecas"].toArray(), used);
        group.pieces.removeIf([](const QString& id) { return !IsPanel(id); });
        const auto size = [&object](const char* key) {
            return qBound(kMinFloatingPx, object[QLatin1String(key)].toInt(), kMaxScreenPx);
        };
        const auto place = [&object](const char* key) {
            return qBound(-kMaxScreenPx, object[QLatin1String(key)].toInt(), kMaxScreenPx);
        };
        group.rect = QRect(place("x"), place("y"), size("largura"), size("altura"));
        group.own_window = object["janela"].toBool();
        if (!group.pieces.isEmpty()) {
            all.push_back(std::move(group));
        }
    }
    return all;
}

QJsonObject HomesToJson(const QMap<QString, ZoneId>& homes) {
    QJsonObject object;
    for (auto home = homes.begin(); home != homes.end(); ++home) {
        object[home.key()] = QLatin1String(kZoneKeys[static_cast<size_t>(home.value())]);
    }
    return object;
}

// Aba só existe atrás de outro painel da mesma lista; o resto do que vier escrito é ignorado.
QSet<QString> TabbedFromJson(const QJsonArray& array, const InterfaceSpec& spec) {
    QSet<QString> asked;
    for (const QJsonValue& value : array) {
        asked.insert(value.toString());
    }
    QSet<QString> tabbed;
    const auto look = [&](const QStringList& pieces) {
        for (qsizetype i = 1; i < pieces.size(); ++i) {
            if (asked.contains(pieces[i]) && IsPanel(pieces[i]) && IsPanel(pieces[i - 1])) {
                tabbed.insert(pieces[i]);
            }
        }
    };
    for (const ZoneSpec& zone : spec.zones) {
        look(zone.pieces);
    }
    for (const FloatingGroup& group : spec.floating) {
        look(group.pieces);
    }
    return tabbed;
}

void ReadArrangement(const QJsonObject& root, QSet<QString>& used, InterfaceSpec& spec) {
    spec.floating = FloatingFromJson(root["soltos"].toArray(), used);
    spec.tabbed = TabbedFromJson(root["em_abas"].toArray(), spec);
    const QJsonObject heights = root["alturas"].toObject();
    for (auto height = heights.begin(); height != heights.end(); ++height) {
        if (IsPanel(height.key())) {
            spec.panel_heights[height.key()] = qBound(1, height.value().toInt(), kMaxScreenPx);
        }
    }
    for (const QJsonValue& value : root["alturas_exigidas"].toArray()) {
        if (spec.panel_heights.contains(value.toString())) {
            spec.firm_heights.insert(value.toString());
        }
    }
    const QJsonObject homes = root["origem"].toObject();
    for (auto home = homes.begin(); home != homes.end(); ++home) {
        for (const ZoneId id : kAllZones) {
            if (IsPanel(home.key()) && home.value().toString() == QLatin1String(kZoneKeys[static_cast<size_t>(id)])) {
                spec.homes[home.key()] = id;
            }
        }
    }
}

// Barras de fábrica que ganharam peças. A cópia que ainda tem a antiga, sem nenhuma mudança, ganha a
// nova; quem já arrumou a sua fica com ela.
struct ReplacedBar {
    int revision;   // a partir de qual a antiga só existe se a pessoa a montou assim
    ZoneId zone;
    const char* factory;
    QStringList pieces;
};

const std::vector<ReplacedBar>& ReplacedBars() {
    static const std::vector<ReplacedBar> bars{
        {1, ZoneId::Top1, "estudio", {"menub", "abas", "esp1", "tam", "opa", "esp2", "interface", "desf", "imers"}},
        {2, ZoneId::Top1, "estudio", {"menub", "abas", "pinc", "tam", "opa", "suav", "interface", "desf", "imers"}},
        {2, ZoneId::Top2, "essencial", {"desf", "tam", "opa"}},
        {2, ZoneId::Top1, "imersivo",
         {"menub", "abas", "esp1", "pinceis", "tam", "opa", "cor", "esp2", "desf", "interface"}},
    };
    return bars;
}

void AdoptNewBars(InterfaceSpec& spec, int revision) {
    for (const ReplacedBar& bar : ReplacedBars()) {
        ZoneSpec& zone = spec.At(bar.zone);
        if (revision < bar.revision && zone.pieces == bar.pieces) {
            zone.pieces = FindFactory(QString::fromLatin1(bar.factory))->At(bar.zone).pieces;
            return;
        }
    }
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
    QJsonObject heights;
    for (auto height = spec.panel_heights.begin(); height != spec.panel_heights.end(); ++height) {
        heights[height.key()] = height.value();
    }
    // Em ordem: o mesmo arranjo grava sempre o mesmo arquivo.
    QStringList tabbed = spec.tabbed.values();
    tabbed.sort();
    QStringList firm = spec.firm_heights.values();
    firm.sort();
    const QJsonObject root{
        {"formato", QLatin1String(kFormat)},
        {"versao", kVersion},
        {"revisao", kRevision},
        {"nome", spec.name},
        {"feita_de", spec.based_on},
        {"nomes_nas_ferramentas", spec.tool_names},
        {"esconder_pintando", spec.hide_while_painting},
        {"distancia_da_borda", spec.edge_px},
        {"zonas", zones},
        {"soltos", FloatingToJson(spec.floating)},
        {"em_abas", QJsonArray::fromStringList(tabbed)},
        {"alturas", heights},
        {"alturas_exigidas", QJsonArray::fromStringList(firm)},
        {"origem", HomesToJson(spec.homes)},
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
    ReadArrangement(root, used, spec);
    if (root["revisao"].toInt() < kRevision) {
        AdoptNewBars(spec, root["revisao"].toInt());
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

namespace {

QString& FolderStorage() {
    static QString folder;
    return folder;
}

} // namespace

void SetInterfacesFolder(const QString& folder) {
    FolderStorage() = folder;
}

QString InterfacesFolder() {
    QString folder = FolderStorage();
    if (folder.isEmpty()) {
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        folder = data.filePath(QLatin1String(kInterfacesFolderName));
    }
    QDir().mkpath(folder);
    return folder;
}

QString FreeCopyName(const QString& factory_name) {
    const QString base = UiText::tr("Meu %1").arg(factory_name);
    QString name = base;
    for (int number = 2; QFile::exists(PathFor(name)); ++number) {
        name = QStringLiteral("%1 %2").arg(base).arg(number);
    }
    return name;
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
            // Vale o nome do arquivo: quem copia ou renomeia na pasta espera ver esse nome.
            spec->name = QUrl::fromPercentEncoding(file.chopped(qsizetype(sizeof(kInterfaceSuffix)) - 1).toUtf8());
            saved.push_back(*std::move(spec));
        }
    }
    return saved;
}

} // namespace Draw::Zones
