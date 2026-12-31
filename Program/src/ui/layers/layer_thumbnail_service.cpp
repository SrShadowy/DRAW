#include "layer_thumbnail_service.hpp"
#include "../theme/live_theme.hpp"
#include "../theme/theme.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/layers/layer.hpp"
#include "../../render/blend_modes.hpp"
#include <QCoreApplication>
#include <QImage>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>
#include <memory>
#include <unordered_map>
#include <vector>
#include <algorithm>

namespace Draw {

namespace {

constexpr int kThumbWidth = 30;
constexpr int kThumbHeight = 30;
constexpr int kCheckerCellPx = 5;
constexpr char kThumbSeqProp[] = "_draw_thumb_seq";

struct CacheKey {
    const Canvas* canvas = nullptr;
    int layer_id = 0;

    bool operator==(const CacheKey& o) const noexcept {
        return canvas == o.canvas && layer_id == o.layer_id;
    }
};

struct CacheKeyHash {
    size_t operator()(const CacheKey& k) const noexcept {
        return std::hash<const Canvas*>{}(k.canvas) ^ (std::hash<int>{}(k.layer_id) << 1);
    }
};

struct CacheEntry {
    uint64_t fingerprint = 0;
    QPixmap pixmap;
};

// Um ladrilho da camada dividido com a tarefa de miniatura: o mesmo ladrilho, sem copiar pixel.
// Enquanto a tarefa o segura, a camada copia o ladrilho antes de escrever nele (cópia na escrita de
// SparseGrid), então a tarefa lê sempre o estado do instante do pedido.
struct SharedTile {
    int32_t tx = 0;
    int32_t ty = 0;
    std::shared_ptr<const Tile> tile;
};

struct ThumbnailBackdrop {
    QImage checker;
    QColor frame;
};

// O que a tarefa precisa da camada. É só para leitura e deve ser liberado na thread da interface,
// entre um evento e outro (mesma regra de ShareCanvasSnapshot).
struct ThumbnailJobData {
    int32_t canvas_width = 0;
    int32_t canvas_height = 0;
    bool has_layer_color = false;
    Color32 layer_color;
    Color32 sub_color;
    std::vector<SharedTile> tiles;
    ThumbnailBackdrop backdrop;
};

std::unordered_map<CacheKey, CacheEntry, CacheKeyHash> s_thumb_cache;
std::unordered_map<int, uint64_t> s_layer_invalidated_seq;
uint64_t s_next_request_seq = 0;
uint64_t s_clear_epoch_seq = 0;

QColor ThumbnailFrameColor() {
    return LiveTheme::Tone(QColor(55, 58, 70));
}

void PaintCheckerboardBackground(QPainter& p) {
    for (int y = 0; y < kThumbHeight; y += kCheckerCellPx) {
        for (int x = 0; x < kThumbWidth; x += kCheckerCellPx) {
            const bool even = ((x / kCheckerCellPx + y / kCheckerCellPx) % 2 == 0);
            p.fillRect(x, y, kCheckerCellPx, kCheckerCellPx,
                       LiveTheme::Tone(even ? QColor(42, 42, 46) : QColor(32, 32, 35)));
        }
    }
    p.setPen(ThumbnailFrameColor());
    p.drawRect(0, 0, kThumbWidth - 1, kThumbHeight - 1);
}

// O fundo da miniatura, nas cores do tema. Só na thread da interface: as outras recebem a cópia pronta.
ThumbnailBackdrop MakeBackdrop() {
    static ThumbnailBackdrop s_backdrop;
    static quint64 s_revision = 0;
    if (s_revision != Theme::Revision()) {
        QImage img(kThumbWidth, kThumbHeight, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        PaintCheckerboardBackground(p);
        p.end();
        s_backdrop = {img, ThumbnailFrameColor()};
        s_revision = Theme::Revision();
    }
    return s_backdrop;
}

QPixmap MakeBaseCheckerboard() {
    return QPixmap::fromImage(MakeBackdrop().checker);
}

uint64_t ComputeFingerprint(const Layer* layer) {
    if (!layer || layer->Grid().ActiveTileCount() == 0) {
        return 0;
    }

    uint64_t tile_rev_sum = 0;
    bool has_any_pixel = false;
    layer->Grid().ForEachTileConst([&](int32_t, int32_t, const Tile& t) {
        if (!t.IsCompletelyTransparent()) {
            has_any_pixel = true;
            tile_rev_sum += static_cast<uint64_t>(t.Revision()) + 1u;
        }
    });

    if (!has_any_pixel) {
        return 0;
    }

    uint64_t fp = static_cast<uint64_t>(layer->Revision()) + 1u;
    fp = fp * 1000003u + static_cast<uint64_t>(layer->Grid().ActiveTileCount());
    fp = fp * 1000003u + tile_rev_sum;
    fp ^= static_cast<uint64_t>(layer->Mode()) << 8;
    fp ^= static_cast<uint64_t>(static_cast<int>(layer->Opacity() * 255.0f));
    if (layer->HasLayerColor()) {
        fp ^= (static_cast<uint64_t>(layer->LayerColor().r) << 24) |
              (static_cast<uint64_t>(layer->LayerColor().g) << 16) |
              (static_cast<uint64_t>(layer->LayerColor().b) << 8);
    }
    fp = fp * 1000003u + (LiveTheme::IsLight() ? 1u : 0u);   // o fundo é outro
    return (fp == 0) ? 1u : fp;
}

void DrawTileIntoThumbnail(QPainter& p, int32_t tx, int32_t ty, const Color32* tile_pixels,
                           bool has_lc, Color32 lc, Color32 sc,
                           double off_x, double off_y, double scale) {
    QRectF dst(off_x + tx * Tile::SIZE * scale,
               off_y + ty * Tile::SIZE * scale,
               Tile::SIZE * scale, Tile::SIZE * scale);

    int dw = std::max(1, static_cast<int>(std::round(dst.width())));
    int dh = std::max(1, static_cast<int>(std::round(dst.height())));

    if (has_lc) {
        QImage colored_tile(Tile::SIZE, Tile::SIZE, QImage::Format_ARGB32_Premultiplied);
        uint32_t* dst_px = reinterpret_cast<uint32_t*>(colored_tile.bits());
        for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
            Color32 s = tile_pixels[i];
            if (s.a == 0) {
                dst_px[i] = 0;
                continue;
            }
            s = ApplyLayerColor(s, lc, sc);
            uint32_t a = s.a;
            uint32_t pr = (static_cast<uint32_t>(s.r) * a + 128u) / 255u;
            uint32_t pg = (static_cast<uint32_t>(s.g) * a + 128u) / 255u;
            uint32_t pb = (static_cast<uint32_t>(s.b) * a + 128u) / 255u;
            dst_px[i] = (a << 24) | (pr << 16) | (pg << 8) | pb;
        }
        QImage mini = colored_tile.scaled(dw, dh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage(dst, mini);
    } else {
        QImage tile_img(reinterpret_cast<const uchar*>(tile_pixels),
                        Tile::SIZE, Tile::SIZE, Tile::SIZE * sizeof(Color32),
                        QImage::Format_RGBA8888);
        QImage mini = tile_img.scaled(dw, dh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage(dst, mini);
    }
}

void ComputeThumbTransform(int32_t canvas_w, int32_t canvas_h,
                           double& scale, double& off_x, double& off_y) {
    scale = std::min(static_cast<double>(kThumbWidth) / canvas_w,
                     static_cast<double>(kThumbHeight) / canvas_h);
    off_x = (kThumbWidth - canvas_w * scale) * 0.5;
    off_y = (kThumbHeight - canvas_h * scale) * 0.5;
}

template <typename EmitTilesFn>
QImage RenderThumbnailWithTileFn(int32_t canvas_w, int32_t canvas_h, const ThumbnailBackdrop& backdrop,
                                 EmitTilesFn&& emit_tiles) {
    if (canvas_w <= 0 || canvas_h <= 0) {
        return backdrop.checker;
    }

    QImage thumb(kThumbWidth, kThumbHeight, QImage::Format_ARGB32_Premultiplied);
    thumb.fill(Qt::transparent);

    QPainter p(&thumb);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(0, 0, backdrop.checker);

    double scale{};
    double off_x{};
    double off_y{};
    ComputeThumbTransform(canvas_w, canvas_h, scale, off_x, off_y);
    emit_tiles(p, off_x, off_y, scale);

    p.setPen(backdrop.frame);
    p.drawRect(0, 0, kThumbWidth - 1, kThumbHeight - 1);
    p.end();
    return thumb;
}

QImage GenerateThumbnailImageSync(const Canvas* canvas, const Layer* layer) {
    if (!layer || layer->Type() == LayerType::Folder || !canvas) {
        return MakeBackdrop().checker;
    }
    const bool has_lc = layer->HasLayerColor();
    const Color32 lc = layer->LayerColor();
    const Color32 sc = layer->SubColor();

    return RenderThumbnailWithTileFn(canvas->Width(), canvas->Height(), MakeBackdrop(),
        [&](QPainter& p, double off_x, double off_y, double scale) {
            layer->Grid().ForEachTileConst([&](int32_t tx, int32_t ty, const Tile& t) {
                if (t.IsCompletelyTransparent()) {
                    return;
                }
                DrawTileIntoThumbnail(p, tx, ty, t.Data(), has_lc, lc, sc, off_x, off_y, scale);
            });
        });
}

QImage RenderThumbnailFromSnapshot(const ThumbnailJobData& job) {
    return RenderThumbnailWithTileFn(job.canvas_width, job.canvas_height, job.backdrop,
        [&](QPainter& p, double off_x, double off_y, double scale) {
            for (const SharedTile& shared : job.tiles) {
                DrawTileIntoThumbnail(p, shared.tx, shared.ty, shared.tile->Data(),
                                      job.has_layer_color, job.layer_color, job.sub_color,
                                      off_x, off_y, scale);
            }
        });
}

// Na mesma ordem em que GenerateThumbnailImageSync percorre a camada: as duas miniaturas saem iguais.
std::shared_ptr<const ThumbnailJobData> CaptureJobData(const Canvas& canvas, const Layer& layer) {
    auto job = std::make_shared<ThumbnailJobData>();
    job->canvas_width = canvas.Width();
    job->canvas_height = canvas.Height();
    job->has_layer_color = layer.HasLayerColor();
    job->layer_color = layer.LayerColor();
    job->sub_color = layer.SubColor();
    job->backdrop = MakeBackdrop();
    job->tiles.reserve(layer.Grid().ActiveTileCount());

    for (const auto& [key, tile] : layer.Grid().Tiles()) {
        if (!tile || tile->IsCompletelyTransparent()) {
            continue;
        }
        job->tiles.push_back({SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key), tile});
    }
    return job;
}

void ApplyStaticOrCachedResult(QLabel* label, const CacheKey& key, uint64_t fp,
                               const QPixmap& pm, bool bump_seq) {
    if (bump_seq) {
        label->setProperty(kThumbSeqProp, static_cast<qulonglong>(++s_next_request_seq));
    }
    label->setPixmap(pm);
    if (fp != 0 && key.canvas != nullptr) {
        s_thumb_cache[key] = {fp, pm};
    }
}

} // namespace

void LayerThumbnailService::UpdateThumbnail(QLabel* label, const Canvas* canvas, const Layer* layer) {
    if (!label) {
        return;
    }

    if (!layer || layer->Type() == LayerType::Folder ||
        !canvas || canvas->Width() <= 0 || canvas->Height() <= 0) {
        ApplyStaticOrCachedResult(label, {}, 0, MakeBaseCheckerboard(), true);
        return;
    }

    const uint64_t fp = ComputeFingerprint(layer);
    if (fp == 0) {
        ApplyStaticOrCachedResult(label, {}, 0, MakeBaseCheckerboard(), true);
        return;
    }

    const CacheKey key{canvas, layer->Id()};
    auto it = s_thumb_cache.find(key);
    if (it != s_thumb_cache.end() && it->second.fingerprint == fp) {
        ApplyStaticOrCachedResult(label, key, fp, it->second.pixmap, true);
        return;
    }

    const QPixmap pm = QPixmap::fromImage(GenerateThumbnailImageSync(canvas, layer));
    ApplyStaticOrCachedResult(label, key, fp, pm, true);
}

void LayerThumbnailService::UpdateThumbnailAsync(QLabel* label, const Canvas* canvas, const Layer* layer) {
    if (!label) {
        return;
    }

    if (!layer || layer->Type() == LayerType::Folder ||
        !canvas || canvas->Width() <= 0 || canvas->Height() <= 0) {
        ApplyStaticOrCachedResult(label, {}, 0, MakeBaseCheckerboard(), true);
        return;
    }

    const uint64_t fp = ComputeFingerprint(layer);
    if (fp == 0) {
        ApplyStaticOrCachedResult(label, {}, 0, MakeBaseCheckerboard(), true);
        return;
    }

    const CacheKey key{canvas, layer->Id()};
    auto it = s_thumb_cache.find(key);
    if (it != s_thumb_cache.end() && it->second.fingerprint == fp) {
        label->setProperty(kThumbSeqProp, static_cast<qulonglong>(++s_next_request_seq));
        label->setPixmap(it->second.pixmap);
        return;
    }

    if (label->pixmap().isNull()) {
        label->setPixmap(MakeBaseCheckerboard());
    }

    const uint64_t seq = ++s_next_request_seq;
    label->setProperty(kThumbSeqProp, static_cast<qulonglong>(seq));

    const int layer_id = layer->Id();
    std::shared_ptr<const ThumbnailJobData> job = CaptureJobData(*canvas, *layer);
    QPointer<QLabel> safe_label(label);

    QThreadPool::globalInstance()->start(
        [safe_label, key, fp, seq, layer_id, job = std::move(job)]() mutable {
            QImage rendered = RenderThumbnailFromSnapshot(*job);
            QObject* app = QCoreApplication::instance();
            if (!app) {
                return;
            }
            // Os ladrilhos divididos voltam com o resultado e são liberados na thread da interface.
            QMetaObject::invokeMethod(
                app,
                [safe_label, key, fp, seq, layer_id, img = std::move(rendered),
                 released = std::move(job)]() {
                    if (seq <= s_clear_epoch_seq) {
                        return;
                    }
                    auto inv_it = s_layer_invalidated_seq.find(layer_id);
                    if (inv_it != s_layer_invalidated_seq.end() && seq <= inv_it->second) {
                        return;
                    }
                    if (!safe_label) {
                        return;
                    }
                    const QPixmap pm = QPixmap::fromImage(img);
                    s_thumb_cache[key] = {fp, pm};
                    if (safe_label->property(kThumbSeqProp).toULongLong() == seq) {
                        safe_label->setPixmap(pm);
                    }
                },
                Qt::QueuedConnection);
        });
}

void LayerThumbnailService::InvalidateCache(int layer_id) {
    s_layer_invalidated_seq[layer_id] = s_next_request_seq;
    for (auto it = s_thumb_cache.begin(); it != s_thumb_cache.end(); ) {
        if (it->first.layer_id == layer_id) {
            it = s_thumb_cache.erase(it);
        } else {
            ++it;
        }
    }
}

void LayerThumbnailService::ClearCache() {
    s_clear_epoch_seq = s_next_request_seq;
    s_layer_invalidated_seq.clear();
    s_thumb_cache.clear();
}

} // namespace Draw
