#include "brush_icon_factory.hpp"
#include "../theme/live_theme.hpp"
#include "brush_icon_options.hpp"
#include "../qt_bridge/brush_tip_qt_adapter.hpp"
#include "../../brush/brush_preset.hpp"

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QByteArray>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>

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

QPixmap TipIconPixmap(const std::shared_ptr<BrushTip>& tip) {
    QPixmap pix(kPresetIconWidth, kPresetIconHeight);
    pix.fill(Qt::transparent);
    const QImage scaled = CachedTipThumb(tip);
    if (!scaled.isNull()) {
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.drawImage(kPresetTipLeftX, kPresetTipY, scaled);
        p.drawImage(kPresetTipRightX, kPresetTipY, scaled);
    }
    return pix;
}

// Ícone com a amostra da ponta feita só quando é desenhado: a paleta cria uma célula por pincel, e
// abrir a máscara de centenas que estão fora da vista era boa parte da abertura do programa.
class TipIconEngine : public QIconEngine {
public:
    explicit TipIconEngine(std::shared_ptr<BrushTip> tip) : tip_(std::move(tip)) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        Ready().paint(painter, rect, Qt::AlignCenter, mode, state);
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return Ready().pixmap(size, mode, state);
    }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        return Ready().pixmap(size / scale, scale, mode, state);
    }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override {
        const QSize full(kPresetIconWidth, kPresetIconHeight);
        return full.width() <= size.width() && full.height() <= size.height() ? full
                                                                            : full.scaled(size, Qt::KeepAspectRatio);
    }
    QIconEngine* clone() const override { return new TipIconEngine(tip_); }

private:
    const QIcon& Ready() {
        if (icon_.isNull()) {
            icon_ = QIcon(TipIconPixmap(tip_));
        }
        return icon_;
    }

    std::shared_ptr<BrushTip> tip_;
    QIcon icon_;
};

// A amostra do traço, para o pincel sem ícone nem ponta próprios.
QIcon DrawStrokeSample(BrushPaintMode mode, double size) {
    QPixmap pix(kPresetIconWidth, kPresetIconHeight);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    QPainterPath path;
    path.moveTo(kStrokeStartX, kStrokeStartY);
    path.cubicTo(kStrokeCtrl1X, kStrokeCtrl1Y, kStrokeCtrl2X, kStrokeCtrl2Y, kStrokeEndX, kStrokeEndY);

    const double pen_width = std::clamp(
        size * kStrokeWidthScale,
        kStrokeMinWidth,
        static_cast<double>(kStrokeMaxWidth));
    p.setPen(QPen(
        LiveTheme::Tone(PresetStrokeColor(mode)),
        pen_width,
        Qt::SolidLine,
        Qt::RoundCap,
        Qt::RoundJoin));
    p.drawPath(path);
    return QIcon(pix);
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

    if (preset.params.custom_tip && preset.params.custom_tip->Width() > 0) {
        return QIcon(new TipIconEngine(preset.params.custom_tip));
    }

    return LiveTheme::Icon([mode = preset.params.mode, size = preset.params.size]() { return DrawStrokeSample(mode, size); });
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
