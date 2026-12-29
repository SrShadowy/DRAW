#include "coop_server_list.hpp"
#include "../../core/base/logger.hpp"
#include "../../net/coop_room_server.hpp"
#include "../common/ui_text.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace Draw {

namespace {

constexpr char kBackupSuffix[] = ".estragado";

bool IsDefault(const QUrl& url) {
    return url == Coop::RoomServerUrl();
}

bool Holds(const std::vector<CoopServerEntry>& entries, const QUrl& url) {
    return std::any_of(entries.begin(), entries.end(), [&](const CoopServerEntry& entry) { return entry.url == url; });
}

} // namespace

QString CoopServerList::DefaultPath() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(kCoopServersFileName);
}

QString CoopServerList::CleanName(const QString& name) {
    QString clean;
    for (const QChar c : name.simplified()) {
        // Os de formato (inverter o sentido, largura zero) fariam um nome parecer outro.
        if (c.isPrint() && c.category() != QChar::Other_Format) {
            clean += c;
        }
    }
    clean.truncate(kMaxCoopServerNameLength);
    if (!clean.isEmpty() && clean.back().isHighSurrogate()) {
        clean.chop(1);
    }
    return clean.trimmed();
}

std::optional<std::vector<CoopServerEntry>> CoopServerList::Parse(const QByteArray& json, ImportCount* count) {
    if (json.size() > kMaxCoopServersFileBytes) {
        return std::nullopt;
    }
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root["version"].toInt() != kCoopServersVersion || !root["servers"].isArray()) {
        return std::nullopt;
    }
    ImportCount seen;
    std::vector<CoopServerEntry> entries;
    for (const QJsonValue value : root["servers"].toArray()) {
        const QJsonObject item = value.toObject();
        const auto url = Coop::ParseRoomServer(item["address"].toString());
        if (!url) {
            ++seen.invalid;
        } else if (IsDefault(*url) || Holds(entries, *url)) {
            ++seen.repeated;
        } else if (entries.size() == kMaxCoopServers) {
            ++seen.no_room;
        } else {
            const QString name = CleanName(item["name"].toString());
            entries.push_back({name.isEmpty() ? Coop::FormatRoomServer(*url) : name, *url});
        }
    }
    if (count) {
        *count = seen;
    }
    return entries;
}

QByteArray CoopServerList::Serialize(const std::vector<CoopServerEntry>& entries) {
    QJsonArray servers;
    for (const CoopServerEntry& entry : entries) {
        if (static_cast<size_t>(servers.size()) == kMaxCoopServers) {
            break;
        }
        servers.append(QJsonObject{{"name", entry.name}, {"address", Coop::FormatRoomServer(entry.url)}});
    }
    return QJsonDocument(QJsonObject{{"version", kCoopServersVersion}, {"servers", servers}}).toJson();
}

QString CoopServerList::BackupPath() const {
    return path_ + kBackupSuffix;
}

CoopServerList::LoadState CoopServerList::Load(const QString& path) {
    path_ = path;
    entries_.clear();
    may_save_ = true;
    QFile file(path);
    if (!file.exists()) {
        return LoadState::Missing;
    }
    if (file.open(QIODevice::ReadOnly)) {
        // Um byte a mais que o teto basta para Parse recusar, sem ler um arquivo enorme inteiro.
        if (auto entries = Parse(file.read(kMaxCoopServersFileBytes + 1))) {
            entries_ = std::move(*entries);
            return LoadState::Loaded;
        }
        file.close();
    }
    QFile::remove(BackupPath());
    may_save_ = QFile::copy(path, BackupPath());
    LOG_WARN("Coop", "Lista de servidores estragada; copia guardada: {}", may_save_ ? "sim" : "nao");
    return LoadState::Damaged;
}

bool CoopServerList::Save() const {
    if (!may_save_ || path_.isEmpty() || !QDir().mkpath(QFileInfo(path_).path())) {
        return false;
    }
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(Serialize(entries_));
    return file.commit();
}

const CoopServerEntry* CoopServerList::Find(const QUrl& url) const {
    const auto it = std::find_if(entries_.begin(), entries_.end(),
                                 [&](const CoopServerEntry& entry) { return entry.url == url; });
    return it == entries_.end() ? nullptr : &*it;
}

CoopServerList::AddState CoopServerList::Add(const QString& name, const QUrl& url) {
    if (IsDefault(url) || Find(url)) {
        return AddState::Repeated;
    }
    if (entries_.size() >= kMaxCoopServers) {
        return AddState::Full;
    }
    const QString clean = CleanName(name);
    entries_.push_back({clean.isEmpty() ? Coop::FormatRoomServer(url) : clean, url});
    return AddState::Added;
}

void CoopServerList::Remove(const QUrl& url) {
    std::erase_if(entries_, [&](const CoopServerEntry& entry) { return entry.url == url; });
}

bool CoopServerList::KeepInUse(const QUrl& url) {
    if (IsDefault(url) || Find(url)) {
        return false;
    }
    entries_.push_back({Coop::FormatRoomServer(url), url});
    return true;
}

std::optional<CoopServerList::ImportCount> CoopServerList::Import(const QByteArray& json) {
    ImportCount count;
    const auto incoming = Parse(json, &count);
    if (!incoming) {
        return std::nullopt;
    }
    for (const CoopServerEntry& entry : *incoming) {
        switch (Add(entry.name, entry.url)) {
            case AddState::Added: ++count.added; break;
            case AddState::Repeated: ++count.repeated; break;
            case AddState::Full: ++count.no_room; break;
        }
    }
    return count;
}

QString CoopServerList::NameOf(const QUrl& url) const {
    if (IsDefault(url)) {
        return UiText::tr("DRAW (padrão)");
    }
    const CoopServerEntry* entry = Find(url);
    return entry ? entry->name : Coop::FormatRoomServer(url);
}

} // namespace Draw
