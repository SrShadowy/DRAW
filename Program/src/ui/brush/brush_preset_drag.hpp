#pragma once

// F34a — o arraste de um pincel carrega o id estável do preset, nunca o índice da paleta: a ordem
// muda ao reordenar, e o índice não identifica o pincel (I1).
#include "../../brush/brush_preset.hpp"

#include <QMimeData>
#include <QString>

namespace Draw {

inline constexpr char kBrushPresetIdMime[] = "application/x-draw-brush-preset-id";

inline QString BrushPresetKey(const BrushPreset& preset) {
    return QString::fromStdString(preset.id.empty() ? preset.name : preset.id);
}

inline QMimeData* MakeBrushPresetIdMime(const QString& preset_id) {
    auto* mime = new QMimeData();
    mime->setData(QString::fromLatin1(kBrushPresetIdMime), preset_id.toUtf8());
    return mime;
}

inline QString BrushPresetIdFromMime(const QMimeData* mime) {
    if (!mime || !mime->hasFormat(QString::fromLatin1(kBrushPresetIdMime))) {
        return {};
    }
    return QString::fromUtf8(mime->data(QString::fromLatin1(kBrushPresetIdMime)));
}

} // namespace Draw
