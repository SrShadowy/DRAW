#include "interface_choice.hpp"

#include "../common/ui_text.hpp"
#include "interface_file.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace Draw::Zones {

namespace {

constexpr char kChoiceFile[] = "em_uso.json";
constexpr char kFactoryKey[] = "fabrica";
constexpr char kFileKey[] = "arquivo";
constexpr char kColorsKey[] = "cores_da_interface";
constexpr qint64 kMaxChoiceBytes = 4096;

QString ChoicePath() {
    return QDir(InterfacesFolder()).filePath(QLatin1String(kChoiceFile));
}

QJsonObject ReadChoice() {
    QFile file(ChoicePath());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.read(kMaxChoiceBytes)).object() : QJsonObject();
}

// Sem nada a lembrar, o arquivo sai: é o DRAW como veio.
bool WriteChoice(const QJsonObject& choice, QString* error) {
    const QString path = ChoicePath();
    if (choice.isEmpty()) {
        const bool gone = !QFile::exists(path) || QFile::remove(path);
        if (!gone && error) {
            *error = UiText::tr("Não deu para apagar %1.").arg(path);
        }
        return gone;
    }
    QSaveFile file(path);
    const QByteArray bytes = QJsonDocument(choice).toJson();
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) {
        return true;
    }
    if (error) {
        *error = UiText::tr("Não deu para gravar %1: %2").arg(path, file.errorString());
    }
    return false;
}

} // namespace

QString RequestFor(const InterfaceSpec& spec) {
    return spec.IsFactory() ? spec.factory_key : PathFor(spec.name);
}

QString ChosenInterface() {
    const QJsonObject choice = ReadChoice();
    const QString factory = choice[QLatin1String(kFactoryKey)].toString();
    if (!factory.isEmpty()) {
        return factory;
    }
    // Só o nome do arquivo: a pasta de dados pode mudar de lugar.
    const QString name = QFileInfo(choice[QLatin1String(kFileKey)].toString()).fileName();
    return name.isEmpty() ? QString() : QDir(InterfacesFolder()).filePath(name);
}

std::optional<InterfaceSpec> FindInterface(const QString& request, QString* error) {
    if (const InterfaceSpec* factory = FindFactory(request)) {
        return *factory;
    }
    return request.isEmpty() ? std::nullopt : LoadInterface(request, error);
}

bool UsesInterfaceColors() {
    return ReadChoice()[QLatin1String(kColorsKey)].toBool();
}

bool RememberInterfaceColors(bool on, QString* error) {
    QJsonObject choice = ReadChoice();
    if (on == choice[QLatin1String(kColorsKey)].toBool()) {
        return true;
    }
    choice.remove(QLatin1String(kColorsKey));
    if (on) {
        choice[QLatin1String(kColorsKey)] = true;
    }
    return WriteChoice(choice, error);
}

bool RememberInterface(const QString& request, QString* error) {
    QJsonObject choice = ReadChoice();
    choice.remove(QLatin1String(kFactoryKey));
    choice.remove(QLatin1String(kFileKey));
    if (FindFactory(request)) {
        choice[QLatin1String(kFactoryKey)] = request;
    } else if (!request.isEmpty()) {
        choice[QLatin1String(kFileKey)] = QFileInfo(request).fileName();
    }
    return WriteChoice(choice, error);
}

bool HasMenu(const InterfaceSpec& spec) {
    for (const ZoneSpec& zone : spec.zones) {
        if (zone.on && (zone.pieces.contains(QStringLiteral("menu")) || zone.pieces.contains(QStringLiteral("menub")))) {
            return true;
        }
    }
    return false;
}

QString ShownName(const InterfaceSpec& spec) {
    if (spec.factory_key == "classico") {
        return UiText::tr("Clássico");
    }
    if (spec.factory_key == "estudio") {
        return UiText::tr("Estúdio");
    }
    if (spec.factory_key == "essencial") {
        return UiText::tr("Essencial");
    }
    if (spec.factory_key == "imersivo") {
        return UiText::tr("Imersivo");
    }
    return spec.name;
}

QString DetailsOf(const InterfaceSpec& spec) {
    if (spec.factory_key == "classico") {
        return UiText::tr("Tudo à vista, com os painéis dos dois lados.");
    }
    if (spec.factory_key == "estudio") {
        return UiText::tr("Mais controle: colunas completas que se recolhem e voltam quando a caneta chega perto.");
    }
    if (spec.factory_key == "essencial") {
        return UiText::tr("O desenho em primeiro lugar: ferramentas, cor e camadas; o resto abre num toque.");
    }
    if (spec.factory_key == "imersivo") {
        return UiText::tr("Só o desenho. Tudo fica escondido nas bordas e aparece quando a caneta chega perto.");
    }
    return UiText::tr("Criada por você.");
}

} // namespace Draw::Zones
