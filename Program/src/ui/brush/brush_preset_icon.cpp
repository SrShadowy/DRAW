#include "brush_icon_factory.hpp"
#include "brush_icon_options.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_preset.hpp"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <memory>
#include <unordered_map>

namespace Draw {

namespace {

constexpr int kPresetIconWidth = 36;
constexpr int kPresetIconHeight = 20;
constexpr int kPresetIconSizePx = 14;   // mesmo tamanho da amostra desenhada na célula
constexpr int kPresetTipThumbSize = 18;
constexpr int kPresetTipLeftX = 1;
constexpr int kPresetTipRightX = 17;
constexpr int kPresetTipY = 1;

constexpr int kStrokeStartX = 3;
constexpr int kStrokeStartY = 14;
constexpr int kStrokeCtrl1X = 11;
constexpr int kStrokeCtrl1Y = 4;
constexpr int kStrokeCtrl2X = 25;
constexpr int kStrokeCtrl2Y = 16;
constexpr int kStrokeEndX = 33;
constexpr int kStrokeEndY = 6;

constexpr double kStrokeWidthScale = 0.25;
constexpr double kStrokeMinWidth = 1.5;
constexpr int kStrokeMaxWidth = 7;

QColor PresetStrokeColor(BrushPaintMode mode) {
    switch (mode) {
    case BrushPaintMode::Eraser:
        return QColor(255, 130, 150);
    case BrushPaintMode::WaterColor:
        return QColor(130, 200, 255, 200);
    case BrushPaintMode::Marker:
        return QColor(255, 220, 100, 160);
    default:
        return QColor(230, 238, 248);
    }
}

// Miniatura da ponta já reduzida, por ponta. BrushTip é imutável, então a mesma ponta dá sempre a
// mesma miniatura; a grade refaz todas as células a cada tecla da busca e reduzir uma ponta grande
// com suavização era o que mais pesava. O weak_ptr invalida a entrada quando a ponta é liberada
// (um endereço reaproveitado por outra ponta não acha a miniatura antiga).
struct TipThumbEntry {
    std::weak_ptr<BrushTip> tip;
    QImage thumb;
};

constexpr size_t kTipThumbSweepThreshold = 512;   // varre as pontas liberadas acima disto

QImage CachedTipThumb(const std::shared_ptr<BrushTip>& tip) {
    static std::unordered_map<const BrushTip*, TipThumbEntry> cache;
    const auto it = cache.find(tip.get());
    if (it != cache.end() && it->second.tip.lock() == tip) {
        return it->second.thumb;
    }

    const QImage tip_img = BrushTipToQImage(*tip);
    const QImage thumb = tip_img.isNull()
        ? QImage()
        : tip_img.scaled(kPresetTipThumbSize, kPresetTipThumbSize, Qt::KeepAspectRatio,
                         Qt::SmoothTransformation);
    if (cache.size() >= kTipThumbSweepThreshold) {
        std::erase_if(cache, [](const auto& entry) { return entry.second.tip.expired(); });
    }
    cache[tip.get()] = TipThumbEntry{tip, thumb};
    return thumb;
}

} // namespace

QIcon BrushIconFactory::GetPresetIcon(const BrushPreset& preset) {
    // F34b: um ícone de identificação substitui a amostra do traço; vazio segue o caminho de antes.
    if (const auto icon_tool = PresetIconTool(preset.icon_key)) {
        return BrushIconFactory::GetIcon(*icon_tool, kPresetIconSizePx);
    }

    QPixmap pix(kPresetIconWidth, kPresetIconHeight);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    if (preset.params.custom_tip) {
        const QImage scaled = CachedTipThumb(preset.params.custom_tip);
        if (!scaled.isNull()) {
            p.drawImage(kPresetTipLeftX, kPresetTipY, scaled);
            p.drawImage(kPresetTipRightX, kPresetTipY, scaled);
            return QIcon(pix);
        }
    }

    QPainterPath path;
    path.moveTo(kStrokeStartX, kStrokeStartY);
    path.cubicTo(kStrokeCtrl1X, kStrokeCtrl1Y, kStrokeCtrl2X, kStrokeCtrl2Y, kStrokeEndX, kStrokeEndY);

    const double pen_width = std::clamp(
        preset.params.size * kStrokeWidthScale,
        kStrokeMinWidth,
        static_cast<double>(kStrokeMaxWidth));
    p.setPen(QPen(
        PresetStrokeColor(preset.params.mode),
        pen_width,
        Qt::SolidLine,
        Qt::RoundCap,
        Qt::RoundJoin));
    p.drawPath(path);
    return QIcon(pix);
}

} // namespace Draw
