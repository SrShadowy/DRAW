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

[[nodiscard]] bool IsPlainName(const QString& name) {
    return !name.isEmpty() && QFileInfo(name).fileName() == name;
}

QJsonArray ScribblesToJson(const ReferenceBoard& board) {
    QJsonArray all;
    for (const ReferenceBoard::Scribble& scribble : board.Scribbles()) {
        QJsonArray points;
        for (const QPointF& point : scribble.points) {
            points.append(point.x());
            points.append(point.y());
        }
        all.append(QJsonObject{{"color", scribble.color.name()}, {"width", scribble.width}, {"points", points}});
    }
    return all;
}

void ScribblesFromJson(const QJsonArray& saved, ReferenceBoard& board) {
    for (const QJsonValue& value : saved) {
        const QJsonObject scribble = value.toObject();
        const QJsonArray points = scribble["points"].toArray();
        for (qsizetype i = 0; i + 1 < points.size(); i += 2) {
            const QPointF point(points[i].toDouble(), points[i + 1].toDouble());
            if (i == 0) {
                board.BeginScribble(QColor(scribble["color"].toString()), scribble["width"].toDouble(1), point);
            } else {
                board.ExtendScribble(point);
            }
        }
    }
}

// O .json do quadro só muda depois de as imagens novas estarem no disco, e os arquivos só saem depois dele.
void WriteBoard(const QString& path, const std::vector<PendingImage>& images, const QByteArray& json,
                const QStringList& removed) {
    const QDir folder = QFileInfo(path).dir();
    if (!folder.mkpath(QStringLiteral("."))) {
        return;
    }
    if (!std::all_of(images.begin(), images.end(), WriteImage)) {
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit()) {
        return;
    }
    for (const QString& name : removed) {
        QFile::remove(folder.filePath(name));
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
        QJsonObject saved{{"x", item.center.x()}, {"y", item.center.y()}, {"scale", item.scale},
                          {"rotation", item.rotation_deg}};
        if (!item.IsNote()) {
            const QString name = FileFor(item.image);
            used.insert(name);
            images.push_back({dir.filePath(name), item.image});
            saved["file"] = name;
        }
        WriteReferenceExtras(item, saved);
        items.append(saved);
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
                           {"pan_x", view.pan.x()}, {"pan_y", view.pan.y()}, {"items", items},
                           {"scribbles", ScribblesToJson(board)}};
    BackgroundSave::Shared().Post(
        dir.filePath(file_).toStdString(),
        [path = dir.filePath(file_), images = std::move(images), json = QJsonDocument(root).toJson(), removed = removed_]() {
            WriteBoard(path, images, json, removed);
        });
}

bool ReferenceBoardStore::Load(ReferenceBoard& board, ReferenceView& view) {
    BackgroundSave::Shared().Wait();
    const QDir dir(folder_);
    QFile file(dir.filePath(file_));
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
        const QPointF center(item["x"].toDouble(), item["y"].toDouble());
        ReferenceItem read = MakeReferenceNote(item["note"].toString(), center, 1);
        if (IsPlainName(name)) {   // só arquivos desta pasta
            read.image = QImage(dir.filePath(name));
        }
        if (read.IsNote() && !item.contains("note")) {
            continue;
        }
        ReadReferenceExtras(item, read);
        const qint64 key = read.image.cacheKey();
        const auto index = board.Insert(std::move(read));
        if (!index) {
            continue;
        }
        if (!board.At(*index).IsNote()) {
            files_.insert(key, name);
        }
        board.Scale(*index, item["scale"].toDouble(1), board.At(*index).center);
        board.Rotate(*index, item["rotation"].toDouble());
    }
    ScribblesFromJson(root["scribbles"].toArray(), board);
    view.zoom = root["zoom"].toDouble(1);
    view.rotation_deg = root["rotation"].toDouble();
    view.pan = QPointF(root["pan_x"].toDouble(), root["pan_y"].toDouble());
    return true;
}

void ReferenceBoardStore::Erase(const QString& folder, const QString& file) {
    const QDir dir(folder);
    // Mesma fila e mesmo caminho da gravação: uma que ainda esperava a vez dá lugar a esta.
    BackgroundSave::Shared().Post(dir.filePath(file).toStdString(), [dir, file]() {
        QFile saved(dir.filePath(file));
        if (!saved.open(QIODevice::ReadOnly)) {
            return;
        }
        const QJsonArray items = QJsonDocument::fromJson(saved.readAll()).object()["items"].toArray();
        saved.close();
        if (!saved.remove()) {
            return;
        }
        for (const QJsonValue& item : items) {
            const QString name = item["file"].toString();
            if (IsPlainName(name) && name.endsWith(QStringLiteral(".png"))) {
                QFile::remove(dir.filePath(name));
            }
        }
    });
}

} // namespace Draw
