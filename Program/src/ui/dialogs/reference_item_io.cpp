// O que uma referência guarda no .json além do lugar. Um DRAW anterior ignora estes campos.
#include "reference_item.hpp"

#include <QJsonArray>

namespace Draw {

namespace {

QJsonArray RectToJson(const QRectF& rect) {
    return {rect.x(), rect.y(), rect.width(), rect.height()};
}

QRectF RectFromJson(const QJsonValue& saved) {
    const QJsonArray at = saved.toArray();
    return QRectF(at[0].toDouble(), at[1].toDouble(), at[2].toDouble(), at[3].toDouble());
}

} // namespace

void WriteReferenceExtras(const ReferenceItem& item, QJsonObject& out) {
    const auto flag = [&out](const char* key, bool on) {
        if (on) {
            out[QLatin1String(key)] = true;
        }
    };
    flag("mirrored", item.mirrored);
    flag("gray", !item.gray.isNull());
    flag("grid", item.grid);
    flag("overlay", item.overlay);
    flag("pinned", item.pinned);
    if (!item.crop.isEmpty()) {
        out["crop"] = RectToJson(item.crop);
    }
    if (item.IsLinked()) {
        out["link"] = RectToJson(item.link);
    }
    if (!item.name.isEmpty()) {
        out["name"] = item.name;
    }
    if (item.IsNote()) {
        out["note"] = item.note;
    }
    if (item.inner_zoom > 1) {
        out["inner"] = QJsonArray{item.inner_zoom, item.inner_at.x(), item.inner_at.y()};
    }
    if (!item.lines.isEmpty()) {
        QJsonArray lines;
        for (const QLineF& line : item.lines) {
            lines.append(QJsonArray{line.x1(), line.y1(), line.x2(), line.y2()});
        }
        out["lines"] = lines;
    }
}

void ReadReferenceExtras(const QJsonObject& saved, ReferenceItem& item) {
    item.mirrored = saved["mirrored"].toBool();
    item.grid = saved["grid"].toBool();
    item.overlay = saved["overlay"].toBool();
    item.pinned = saved["pinned"].toBool();
    item.name = saved["name"].toString();
    item.link = RectFromJson(saved["link"]);
    // Um recorte fora da imagem (arquivo mexido à mão) vale como nenhum.
    const QRectF crop = RectFromJson(saved["crop"]);
    item.crop = QRectF(item.image.rect()).contains(crop) ? crop : QRectF();
    if (const QJsonArray inner = saved["inner"].toArray(); inner[0].toDouble() > 1) {
        ZoomInsideReference(item, inner[0].toDouble(), QPointF());
        const double most = 1 - 1 / item.inner_zoom;
        item.inner_at = QPointF(qBound(0.0, inner[1].toDouble(), most), qBound(0.0, inner[2].toDouble(), most));
    }
    for (const QJsonValue& value : saved["lines"].toArray()) {
        const QJsonArray line = value.toArray();
        item.lines.append(QLineF(line[0].toDouble(), line[1].toDouble(), line[2].toDouble(), line[3].toDouble()));
    }
    SetReferenceGray(item, saved["gray"].toBool());
}

} // namespace Draw
