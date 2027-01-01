#include "reference_shelf.hpp"

#include "../../io/background_save.hpp"
#include "../common/ui_text.hpp"
#include "reference_board_store.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <utility>

namespace Draw {

namespace {

const QString kListFile = QStringLiteral("boards.json");
const QString kBoardPrefix = QStringLiteral("board-");

// Só arquivos desta pasta, com nome de quadro: a lista pode ter sido mexida por fora.
bool IsBoardFile(const QString& name) {
    const bool named = name == kFirstReferenceBoardFile ||
                       (name.startsWith(kBoardPrefix) && name.endsWith(QStringLiteral(".json")));
    return named && QFileInfo(name).fileName() == name;
}

void WriteList(const QString& folder, const QByteArray& json) {
    if (!QDir().mkpath(folder)) {
        return;
    }
    QSaveFile file(QDir(folder).filePath(kListFile));
    if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size()) {
        file.commit();
    }
}

} // namespace

ReferenceShelf::ReferenceShelf(QString folder) : folder_(std::move(folder)) {
    Read();
    AddUnlisted();
    if (boards_.empty()) {
        boards_.push_back({kFirstReferenceBoardFile, FreeName()});
    }
    active_ = std::min(active_, boards_.size() - 1);
}

void ReferenceShelf::Read() {
    BackgroundSave::Shared().Wait();
    QFile file(QDir(folder_).filePath(kListFile));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    for (const QJsonValue& value : root["boards"].toArray()) {
        const Entry entry{value["file"].toString(), value["name"].toString()};
        const bool repeated = std::any_of(boards_.begin(), boards_.end(),
                                          [&entry](const Entry& other) { return other.file == entry.file; });
        if (IsBoardFile(entry.file) && !repeated) {
            boards_.push_back(entry);
        }
    }
    active_ = static_cast<size_t>(std::max(0, root["active"].toInt()));
    window_ = root["window"].toObject();
}

void ReferenceShelf::AddUnlisted() {
    const QStringList files = QDir(folder_).entryList({kFirstReferenceBoardFile, kBoardPrefix + QStringLiteral("*.json")},
                                                      QDir::Files, QDir::Name);
    for (const QString& name : files) {
        const bool listed = std::any_of(boards_.begin(), boards_.end(),
                                        [&name](const Entry& entry) { return entry.file == name; });
        if (!listed) {
            boards_.push_back({name, FreeName()});
        }
    }
}

QString ReferenceShelf::FreeName() const {
    for (size_t number = 1;; ++number) {
        const QString name = UiText::tr("Quadro %1").arg(number);
        const bool taken = std::any_of(boards_.begin(), boards_.end(),
                                       [&name](const Entry& entry) { return entry.name == name; });
        if (!taken) {
            return name;
        }
    }
}

void ReferenceShelf::SetActive(size_t index) {
    if (index < boards_.size() && index != active_) {
        active_ = index;
        Save();
    }
}

size_t ReferenceShelf::Add() {
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    boards_.push_back({kBoardPrefix + id + QStringLiteral(".json"), FreeName()});
    Save();
    return boards_.size() - 1;
}

void ReferenceShelf::Rename(size_t index, const QString& name) {
    const QString clean = name.trimmed();
    if (index < boards_.size() && !clean.isEmpty()) {
        boards_[index].name = clean;
        Save();
    }
}

void ReferenceShelf::Move(size_t from, size_t to) {
    if (from >= boards_.size() || to >= boards_.size() || from == to) {
        return;
    }
    const QString active_file = boards_[active_].file;
    Entry moved = std::move(boards_[from]);
    boards_.erase(boards_.begin() + static_cast<std::ptrdiff_t>(from));
    boards_.insert(boards_.begin() + static_cast<std::ptrdiff_t>(to), std::move(moved));
    const auto active = std::find_if(boards_.begin(), boards_.end(),
                                     [&active_file](const Entry& entry) { return entry.file == active_file; });
    active_ = static_cast<size_t>(active - boards_.begin());
    Save();
}

void ReferenceShelf::Remove(size_t index) {
    if (index >= boards_.size() || boards_.size() == 1) {
        return;
    }
    ReferenceBoardStore::Erase(folder_, boards_[index].file);
    boards_.erase(boards_.begin() + static_cast<std::ptrdiff_t>(index));
    if (active_ > index || active_ == boards_.size()) {
        --active_;
    }
    Save();
}

void ReferenceShelf::SetWindow(const QJsonObject& window) {
    if (window != window_) {
        window_ = window;
        Save();
    }
}

void ReferenceShelf::Save() const {
    QJsonArray list;
    for (const Entry& entry : boards_) {
        list.append(QJsonObject{{"file", entry.file}, {"name", entry.name}});
    }
    const QJsonObject root{{"active", static_cast<int>(active_)}, {"boards", list}, {"window", window_}};
    BackgroundSave::Shared().Post(
        QDir(folder_).filePath(kListFile).toStdString(),
        [folder = folder_, json = QJsonDocument(root).toJson()]() { WriteList(folder, json); });
}

} // namespace Draw
