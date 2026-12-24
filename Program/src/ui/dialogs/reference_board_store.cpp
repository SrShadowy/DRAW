#include "reference_board_store.hpp"
#include "../../io/background_save.hpp"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <utility>
#include <vector>

namespace Draw {

namespace {

const QString kBoardFile = QStringLiteral("board.json");

struct PendingImage {
    QString path;
    QImage image;
};

[[nodiscard]] bool WriteImage(const PendingImage& pending) {
    if (QFile::exists(pending.path)) {
        return true;   // a imagem nunca muda: basta uma gravação
    }
    QSaveFile file(pending.path);
    return file.open(QIODevice::WriteOnly) && pending.image.save(&file, "PNG") && file.commit();
}

// O board.json só muda depois de as imagens novas estarem no disco, e os arquivos só saem depois dele.
void WriteBoard(const QString& folder, const std::vector<PendingImage>& images, const QByteArray& json,
                const QStringList& removed) {
    if (!QDir().mkpath(folder)) {
        return;
    }
    if (!std::all_of(images.begin(), images.end(), WriteImage)) {
        return;
    }
    QSaveFile file(QDir(folder).filePath(kBoardFile));
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit()) {
        return;
    }
    for (const QString& name : removed) {
        QFile::remove(QDir(folder).filePath(name));
    }
}

} // namespace

QString ReferenceBoardStore::FileFor(const QImage& image) {
    QString& name = files_[image.cacheKey()];
    if (name.isEmpty()) {
        name = QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".png");
    }
    return name;
}

void ReferenceBoardStore::Post(const ReferenceBoard& board, const ReferenceView& view) {
    const QDir dir(folder_);
    std::vector<PendingImage> images;
    QJsonArray items;
    QSet<QString> used;
    for (size_t i = 0; i < board.Count(); ++i) {
        const ReferenceBoard::Item& item = board.At(i);
        const QString name = FileFor(item.image);
        used.insert(name);
        images.push_back({dir.filePath(name), item.image});
        items.append(QJsonObject{{"file", name}, {"x", item.center.x()}, {"y", item.center.y()},
                                 {"scale", item.scale}, {"rotation", item.rotation_deg}});
    }
    for (auto it = files_.begin(); it != files_.end();) {
        if (used.contains(it.value())) {
            ++it;
            continue;
        }
        removed_.append(it.value());
        it = files_.erase(it);
    }
    const QJsonObject root{{"zoom", view.zoom}, {"rotation", view.rotation_deg},
                           {"pan_x", view.pan.x()}, {"pan_y", view.pan.y()}, {"items", items}};
    BackgroundSave::Shared().Post(
        dir.filePath(kBoardFile).toStdString(),
        [folder = folder_, images = std::move(images), json = QJsonDocument(root).toJson(), removed = removed_]() {
            WriteBoard(folder, images, json, removed);
        });
}

bool ReferenceBoardStore::Load(ReferenceBoard& board, ReferenceView& view) {
    BackgroundSave::Shared().Wait();
    const QDir dir(folder_);
    QFile file(dir.filePath(kBoardFile));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.isEmpty()) {
        return false;
    }
    for (const QJsonValue& value : root["items"].toArray()) {
        const QJsonObject item = value.toObject();
        const QString name = item["file"].toString();
        if (name.isEmpty() || QFileInfo(name).fileName() != name) {
            continue;   // só arquivos desta pasta
        }
        const QImage image(dir.filePath(name));
        const auto index = board.Add(image, QPointF(item["x"].toDouble(), item["y"].toDouble()));
        if (!index) {
            continue;
        }
        files_.insert(image.cacheKey(), name);
        board.Scale(*index, item["scale"].toDouble(1), board.At(*index).center);
        board.Rotate(*index, item["rotation"].toDouble());
    }
    view.zoom = root["zoom"].toDouble(1);
    view.rotation_deg = root["rotation"].toDouble();
    view.pan = QPointF(root["pan_x"].toDouble(), root["pan_y"].toDouble());
    return true;
}

} // namespace Draw
