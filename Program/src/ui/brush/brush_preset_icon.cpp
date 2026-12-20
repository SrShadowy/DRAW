#include "brush_icon_factory.hpp"
#include "brush_icon_options.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_preset.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QByteArray>
#include <algorithm>
#include <cstdint>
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

// F34b: imagem própria do ícone. Desenhada quadrada e grande; o QIcon reduz para a célula/barra.
constexpr int kCustomIconRenderPx = 32;
constexpr std::size_t kCustomIconCacheMax = 64;
constexpr uint64_t kIconHashOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kIconHashPrime = 1099511628211ULL;

uint64_t HashIconBytes(const std::vector<uint8_t>& bytes) noexcept {
    uint64_t h = kIconHashOffsetBasis;
    for (const uint8_t byte : bytes) {
        h ^= byte;
        h *= kIconHashPrime;
    }
    return h ^ (static_cast<uint64_t>(bytes.size()) * kIconHashPrime);
}

QByteArray IconByteArray(const std::vector<uint8_t>& bytes) {
    return QByteArray(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<qsizetype>(bytes.size()));
}

// Cache por conteúdo (a imagem não muda sem mudar os bytes). Trocar de ícone algumas vezes não
// decodifica o PNG a cada célula da paleta.
QPixmap CachedCustomIcon(const std::vector<uint8_t>& bytes) {
    static std::unordered_map<uint64_t, QPixmap> cache;
    const uint64_t key = HashIconBytes(bytes);
    if (const auto it = cache.find(key); it != cache.end()) {
        return it->second;
    }

    QPixmap pix(kCustomIconRenderPx, kCustomIconRenderPx);
    pix.fill(Qt::transparent);
    QImage raster;
    if (raster.loadFromData(bytes.data(), static_cast<int>(bytes.size()))) {
        const QImage scaled =
            raster.scaled(pix.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&pix);
        p.drawImage((pix.width() - scaled.width()) / 2, (pix.height() - scaled.height()) / 2,
                    scaled);
    } else {
        QSvgRenderer renderer(IconByteArray(bytes));
        if (renderer.isValid()) {
            QPainter p(&pix);
            renderer.render(&p);
        }
    }

    if (cache.size() >= kCustomIconCacheMax) {
        cache.clear();
    }
    cache.emplace(key, pix);
    return pix;
}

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
    // F34b: imagem própria importada (a chave do tema tem prioridade se as duas vierem preenchidas).
    if (!preset.icon_image.empty()) {
        return BrushIconFactory::GetCustomPresetIcon(preset.icon_image);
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

QIcon BrushIconFactory::GetCustomPresetIcon(const std::vector<uint8_t>& image_bytes) {
    if (image_bytes.empty()) {
        return QIcon();
    }
    return QIcon(CachedCustomIcon(image_bytes));
}

bool BrushIconFactory::IsPresetImageValid(const std::vector<uint8_t>& image_bytes) {
    if (image_bytes.empty()) {
        return false;
    }
    QImage raster;
    if (raster.loadFromData(image_bytes.data(), static_cast<int>(image_bytes.size())) &&
        !raster.isNull()) {
        return true;
    }
    return QSvgRenderer(IconByteArray(image_bytes)).isValid();
}

} // namespace Draw
