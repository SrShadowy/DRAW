#include "layer_clipboard.hpp"
#include "../../core/canvas/canvas.hpp"
#include "../../core/layers/layer.hpp"
#include "../../core/history/history_manager.hpp"
#include "../../core/base/logger.hpp"
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QImage>
#include <QUrl>
#include <QFileInfo>
#include <algorithm>

namespace Draw {

std::shared_ptr<Layer> LayerClipboard::copied_layer_ = nullptr;
RectI LayerClipboard::copied_rect_;
bool LayerClipboard::copied_from_selection_ = false;
uint64_t LayerClipboard::clipboard_seq_ = 0;

bool LayerClipboard::Copy(Canvas& canvas) {
    Layer* active = canvas.ActiveLayer();
    if (!active || active->Type() == LayerType::Folder) {
        LOG_DEBUG("Clipboard", "Nenhuma camada raster ativa selecionada para cópia");
        return false;
    }

    const Selection& sel = canvas.GetSelection();
    bool has_selection = sel.HasSelection();

    if (has_selection) {
        RectI bounds = sel.Bounds();
        if (bounds.Width() <= 0 || bounds.Height() <= 0) {
            return false;
        }

        auto layer_clip = std::make_shared<Layer>(active->Name() + " (Cópia)", LayerType::Raster);
        layer_clip->SetOpacity(active->Opacity());
        layer_clip->SetBlendMode(active->Mode());
        layer_clip->SetLayerColorEnabled(active->HasLayerColor());
        layer_clip->SetLayerColor(active->LayerColor());
        layer_clip->SetSubColor(active->SubColor());

        QImage qimg(bounds.Width(), bounds.Height(), QImage::Format_ARGB32_Premultiplied);
        qimg.fill(Qt::transparent);

        for (int y = bounds.y0; y < bounds.y1; ++y) {
            int qy = y - bounds.y0;
            auto* scan = reinterpret_cast<QRgb*>(qimg.scanLine(qy));
            for (int x = bounds.x0; x < bounds.x1; ++x) {
                int qx = x - bounds.x0;
                if (!sel.IsSelected(x, y)) {
                    continue;
                }
                Color32 p = active->Grid().GetPixel(x, y);
                if (p.a == 0) {
                    continue;
                }

                uint8_t sel_alpha = (sel.Kind() == SelectionKind::Mask) ? sel.MaskGrid().GetPixel(x, y).a : 255;
                if (sel_alpha < 255) {
                    p.a = static_cast<uint8_t>((static_cast<uint32_t>(p.a) * sel_alpha) / 255u);
                    if (p.a == 0) {
                        continue;
                    }
                }

                layer_clip->Grid().SetPixel(x, y, p);

                uint32_t a = p.a;
                uint32_t pr = (static_cast<uint32_t>(p.r) * a + 128u) / 255u;
                uint32_t pg = (static_cast<uint32_t>(p.g) * a + 128u) / 255u;
                uint32_t pb = (static_cast<uint32_t>(p.b) * a + 128u) / 255u;
                scan[qx] = qRgba(pr, pg, pb, a);
            }
        }

        copied_layer_ = layer_clip;
        copied_rect_ = bounds;
        copied_from_selection_ = true;

        auto* mime = new QMimeData();
        mime->setImageData(qimg);
        mime->setData("application/x-draw-layer", QByteArray::number(++clipboard_seq_));
        QGuiApplication::clipboard()->setMimeData(mime);

        LOG_INFO("Clipboard", "Área de seleção copiada: {}x{} px", bounds.Width(), bounds.Height());
        return true;
    }

    // Sem seleção: Copia a camada inteira
    copied_layer_ = active->Clone();
    copied_from_selection_ = false;

    active->Grid().PruneEmptyTiles();
    RectI bounds = active->Grid().ContentBounds();

    if (!bounds.IsEmpty()) {
        int w = std::max(1, bounds.Width());
        int h = std::max(1, bounds.Height());

        QImage qimg(w, h, QImage::Format_ARGB32_Premultiplied);
        qimg.fill(Qt::transparent);

        for (int y = bounds.y0; y < bounds.y1; ++y) {
            int qy = y - bounds.y0;
            auto* scan = reinterpret_cast<QRgb*>(qimg.scanLine(qy));
            for (int x = bounds.x0; x < bounds.x1; ++x) {
                Color32 p = active->Grid().GetPixel(x, y);
                if (p.a == 0) {
                    continue;
                }
                uint32_t a = p.a;
                uint32_t pr = (static_cast<uint32_t>(p.r) * a + 128u) / 255u;
                uint32_t pg = (static_cast<uint32_t>(p.g) * a + 128u) / 255u;
                uint32_t pb = (static_cast<uint32_t>(p.b) * a + 128u) / 255u;
                scan[x - bounds.x0] = qRgba(pr, pg, pb, a);
            }
        }

        copied_rect_ = bounds;
        auto* mime = new QMimeData();
        mime->setImageData(qimg);
        mime->setData("application/x-draw-layer", QByteArray::number(++clipboard_seq_));
        QGuiApplication::clipboard()->setMimeData(mime);
    } else {
        copied_rect_ = RectI(0, 0, 1, 1);
        QImage qimg(1, 1, QImage::Format_ARGB32_Premultiplied);
        qimg.fill(Qt::transparent);
        auto* mime = new QMimeData();
        mime->setImageData(qimg);
        mime->setData("application/x-draw-layer", QByteArray::number(++clipboard_seq_));
        QGuiApplication::clipboard()->setMimeData(mime);
    }

    LOG_INFO("Clipboard", "Camada '{}' copiada com sucesso", active->Name());
    return true;
}

bool LayerClipboard::Cut(Canvas& canvas, HistoryManager* history) {
    if (!Copy(canvas)) {
        return false;
    }

    if (canvas.GetSelection().HasSelection()) {
        Layer* active = canvas.ActiveLayer();
        if (!active) {
            return false;
        }
        RectI bounds = canvas.GetSelection().Bounds();
        std::unordered_map<uint64_t, TilePtr> old_tiles;
        for (int y = bounds.y0; y < bounds.y1; ++y) {
            for (int x = bounds.x0; x < bounds.x1; ++x) {
                if (canvas.GetSelection().IsSelected(x, y)) {
                    int32_t tx = x / Tile::SIZE;
                    int32_t ty = y / Tile::SIZE;
                    uint64_t k = SparseGrid::MakeKey(tx, ty);
                    if (history && old_tiles.find(k) == old_tiles.end()) {
                        const Tile* orig = active->Grid().GetTile(tx, ty);
                        old_tiles[k] = orig ? std::make_shared<Tile>(*orig) : nullptr;
                    }
                    active->Grid().SetPixel(x, y, Color32::Transparent());
                }
            }
        }
        active->BumpRevision();
        if (history && !old_tiles.empty()) {
            std::vector<std::pair<uint64_t, TilePtr>> old_vec;
            std::vector<std::pair<uint64_t, TilePtr>> new_vec;
            for (const auto& [k, old_t] : old_tiles) {
                int32_t tx = SparseGrid::KeyToTileX(k);
                int32_t ty = SparseGrid::KeyToTileY(k);
                const Tile* cur = active->Grid().GetTile(tx, ty);
                old_vec.emplace_back(k, old_t);
                new_vec.emplace_back(k, cur ? std::make_shared<Tile>(*cur) : nullptr);
            }
            HistoryItem item;
            item.type = HistoryType::TileChange;
            item.description = "Recortar Seleção";
            item.layer_id = active->Id();
            item.old_tiles = std::move(old_vec);
            item.new_tiles = std::move(new_vec);
            history->Push(std::move(item));
        }
        return true;
    }

    // Sem seleção: remove a camada inteira
    size_t idx = canvas.ActiveLayerIndex();
    if (canvas.LayerCount() > 1 && idx < canvas.LayerCount()) {
        LayerPtr layer = canvas.GetLayer(idx)->Clone();
        if (canvas.RemoveLayer(idx) == Status::Success) {
            if (history) {
                history->RecordRemoveLayer(idx, layer);
            }
            LOG_INFO("Clipboard", "Camada recortada e removida");
            return true;
        }
    }
    return false;
}

bool LayerClipboard::Paste(Canvas& canvas, HistoryManager* history) {
    QClipboard* cb = QGuiApplication::clipboard();
    const QMimeData* mime = cb->mimeData();
    if (!mime) {
        return false;
    }

    // Caso 1: Camada interna do DRAW (mesmo documento ou outra aba)
    if (mime->hasFormat("application/x-draw-layer") && copied_layer_ != nullptr) {
        auto pasted = copied_layer_->Clone();
        pasted->SetId(canvas.NextLayerId());
        pasted->BumpRevision();
        pasted->SetName(copied_layer_->Name() + " (Colada)");

        size_t insert_idx = canvas.LayerCount();
        canvas.InsertLayer(insert_idx, pasted);
        canvas.SetActiveLayerIndex(insert_idx);

        if (history) {
            history->RecordAddLayer(insert_idx, pasted);
        }

        LOG_INFO("Clipboard", "Camada colada internamente no topo (posição {})", insert_idx);
        return true;
    }

    // Caso 2: Imagem do sistema (outro programa aberto, printscreen, browser, Discord)
    QImage img;
    if (mime->hasImage()) {
        img = qvariant_cast<QImage>(mime->imageData());
        if (img.isNull()) {
            img = cb->image();
        }
    } else if (mime->hasUrls()) {
        const auto urls = mime->urls();
        for (const auto& u : urls) {
            if (u.isLocalFile()) {
                QString local_path = u.toLocalFile();
                if (img.load(local_path)) {
                    break;
                }
            }
        }
    }

    if (img.isNull()) {
        LOG_DEBUG("Clipboard", "Nenhuma imagem válida encontrada no clipboard");
        return false;
    }

    QImage conv = img.convertToFormat(QImage::Format_RGBA8888);
    int img_w = conv.width();
    int img_h = conv.height();

    int ox = 0;
    int oy = 0;
    if (canvas.GetSelection().HasSelection()) {
        RectI sb = canvas.GetSelection().Bounds();
        ox = sb.x0 + (sb.Width() - img_w) / 2;
        oy = sb.y0 + (sb.Height() - img_h) / 2;
    } else {
        ox = (canvas.Width() - img_w) / 2;
        oy = (canvas.Height() - img_h) / 2;
    }

    auto pasted = std::make_shared<Layer>("Imagem Colada", LayerType::Raster);
    pasted->SetId(canvas.NextLayerId());
    pasted->BumpRevision();

    for (int y = 0; y < img_h; ++y) {
        int cy = oy + y;
        const Color32* line = reinterpret_cast<const Color32*>(conv.constScanLine(y));
        for (int x = 0; x < img_w; ++x) {
            int cx = ox + x;
            if (line[x].a > 0) {
                pasted->Grid().SetPixel(cx, cy, line[x]);
            }
        }
    }

    size_t insert_idx = canvas.LayerCount();
    canvas.InsertLayer(insert_idx, pasted);
    canvas.SetActiveLayerIndex(insert_idx);

    if (history) {
        history->RecordAddLayer(insert_idx, pasted);
    }

    LOG_INFO("Clipboard", "Imagem externa colada como nova camada no topo: {}x{} px em ({}, {})", img_w, img_h, ox, oy);
    return true;
}

bool LayerClipboard::CanPaste() {
    QClipboard* cb = QGuiApplication::clipboard();
    const QMimeData* mime = cb->mimeData();
    if (!mime) {
        return false;
    }
    return (mime->hasFormat("application/x-draw-layer") && copied_layer_ != nullptr) ||
           mime->hasImage() || mime->hasUrls();
}

void LayerClipboard::Clear() {
    copied_layer_ = nullptr;
    copied_rect_ = RectI();
    copied_from_selection_ = false;
}

} // namespace Draw
