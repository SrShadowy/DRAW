#include "reference_item.hpp"
#include "reference_board.hpp"

#include "../canvas/canvas_display_filter.hpp"
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QWidget>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kNoteWidth = 230;
constexpr double kNoteMinHeight = 60;
constexpr double kNotePad = 12;
constexpr int kNoteFontPx = 17;
constexpr double kNoteCorner = 6;
constexpr QColor kNotePaper(0xF4, 0xD7, 0x74);
constexpr QColor kNoteInk(0x2B, 0x26, 0x14);

constexpr int kGridParts = 4;
constexpr QColor kLineInk(70, 105, 240, 220);
constexpr QColor kGridInk(70, 105, 240, 130);
constexpr double kLinePx = 1.5;

constexpr double kMinCropPx = 4;
constexpr int kCropShadeAlpha = 140;
constexpr int kPaletteSamplePx = 48;
constexpr int kPaletteBucketShift = 4;      // 16 tons por canal
constexpr int kPaletteApart = 60;           // soma das diferenças entre duas cores

QFont NoteFont() {
    QFont font = QGuiApplication::font();
    font.setPixelSize(kNoteFontPx);
    font.setHintingPreference(QFont::PreferNoHinting);   // a linha quebra no mesmo lugar em qualquer zoom
    return font;
}

int ColorDistance(const QColor& a, const QColor& b) {
    return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue());
}

// A parte da imagem que aparece na moldura: o recorte e, fixada, o zoom de dentro.
QRectF VisibleSource(const ReferenceItem& item) {
    const QRectF whole = item.Source();
    const double part = 1 / item.inner_zoom;
    const double left = item.mirrored ? 1 - item.inner_at.x() - part : item.inner_at.x();
    return QRectF(whole.x() + left * whole.width(), whole.y() + item.inner_at.y() * whole.height(),
                  whole.width() * part, whole.height() * part);
}

} // namespace

ReferenceItem MakeReferenceNote(const QString& text, const QPointF& center, double scale) {
    ReferenceItem item;
    item.center = center;
    item.scale = scale;
    SetReferenceNote(item, text);
    return item;
}

void SetReferenceNote(ReferenceItem& item, const QString& text) {
    item.note = text;
    const QRectF room(0, 0, kNoteWidth - 2 * kNotePad, QWIDGETSIZE_MAX);
    const double height = QFontMetricsF(NoteFont()).boundingRect(room, Qt::TextWordWrap, text).height();
    const double before = item.note_size.height();
    item.note_size = QSizeF(kNoteWidth, std::max(kNoteMinHeight, height + 2 * kNotePad));
    if (before > 0) {
        item.center += RotateReferencePoint(item.rotation_deg, QPointF(0, (item.note_size.height() - before) / 2 * item.scale));
    }
}

QRectF ReferenceNoteRoom(const ReferenceItem& item) {
    const QSizeF room = (item.note_size - QSizeF(2 * kNotePad, 2 * kNotePad)) * item.scale;
    return QRectF(item.center - QPointF(room.width(), room.height()) / 2, room);
}

QFont ReferenceNoteFont(double scale, double dpi) {
    constexpr double kPointsPerInch = 72;
    QFont font = NoteFont();
    font.setPointSizeF(kNoteFontPx * scale * kPointsPerInch / dpi);   // em pixels só cabe tamanho inteiro
    return font;
}

QColor ReferenceNoteInk() {
    return kNoteInk;
}

QPointF ReferenceUvAt(const ReferenceItem& item, const QPointF& point) {
    const QPointF local = RotateReferencePoint(-item.rotation_deg, point - item.center) / item.scale;
    const QSizeF size = item.Size();
    return QPointF(local.x() / size.width() + 0.5, local.y() / size.height() + 0.5);
}

QPointF ReferencePointAt(const ReferenceItem& item, const QPointF& uv) {
    const QSizeF size = item.Size();
    const QPointF local((uv.x() - 0.5) * size.width(), (uv.y() - 0.5) * size.height());
    return item.center + RotateReferencePoint(item.rotation_deg, local * item.scale);
}

bool ReferenceCovers(const ReferenceItem& item, const QPointF& point) {
    if (item.Size().isEmpty() || item.scale <= 0) {
        return false;
    }
    const QPointF uv = ReferenceUvAt(item, point);
    return uv.x() >= 0 && uv.x() <= 1 && uv.y() >= 0 && uv.y() <= 1;
}

QColor ReferenceColorAt(const ReferenceItem& item, const QPointF& uv) {
    const QRectF source = VisibleSource(item);
    const double u = item.mirrored ? 1 - uv.x() : uv.x();
    const QPoint pixel(static_cast<int>(std::floor(source.x() + u * source.width())),
                       static_cast<int>(std::floor(source.y() + uv.y() * source.height())));
    const QImage& shown = item.Shown();
    return shown.valid(pixel) ? shown.pixelColor(pixel) : QColor();
}

void SetReferenceGray(ReferenceItem& item, bool on) {
    if (!on || item.IsNote()) {
        item.gray = QImage();
        return;
    }
    // Os tons são os do P&B do canvas. Sem transparência, um byte por pixel basta.
    const QImage gray = DesaturateImage(item.image.convertToFormat(QImage::Format_ARGB32));
    item.gray = item.image.hasAlphaChannel() ? gray : gray.convertToFormat(QImage::Format_Grayscale8);
}

void CropReference(ReferenceItem& item, const QRectF& part) {
    const QRectF whole = item.Source();
    const double left = item.mirrored ? 1 - part.right() : part.left();
    const QRectF kept(whole.x() + left * whole.width(), whole.y() + part.y() * whole.height(),
                      part.width() * whole.width(), part.height() * whole.height());
    if (item.IsNote() || kept.width() < kMinCropPx || kept.height() < kMinCropPx) {
        return;
    }
    item.center = ReferencePointAt(item, part.center());
    if (item.IsLinked()) {
        item.link = QRectF(item.link.x() + part.x() * item.link.width(), item.link.y() + part.y() * item.link.height(),
                           part.width() * item.link.width(), part.height() * item.link.height());
    }
    item.crop = kept;
    item.lines.clear();   // estavam em fração do que se via antes
    item.inner_zoom = 1;
    item.inner_at = QPointF();
}

void UncropReference(ReferenceItem& item) {
    if (item.crop.isEmpty()) {
        return;
    }
    const QSizeF all = item.image.size();
    const QRectF kept = item.crop;
    const double left = item.mirrored ? all.width() - kept.right() : kept.left();
    CropReference(item, QRectF(-left / kept.width(), -kept.y() / kept.height(), all.width() / kept.width(),
                               all.height() / kept.height()));
    item.crop = QRectF();
}

void ZoomInsideReference(ReferenceItem& item, double factor, const QPointF& uv) {
    const double next = std::clamp(item.inner_zoom * factor, 1.0, ReferenceItem::kMaxInnerZoom);
    const QPointF still = item.inner_at + uv / item.inner_zoom;
    const QPointF at = still - uv / next;
    const double most = 1 - 1 / next;
    item.inner_at = QPointF(std::clamp(at.x(), 0.0, most), std::clamp(at.y(), 0.0, most));
    item.inner_zoom = next;
}

QList<QColor> ReferencePalette(const ReferenceItem& item, int count) {
    if (item.IsNote()) {
        return {};
    }
    struct Bucket {
        int seen = 0;
        int red = 0;
        int green = 0;
        int blue = 0;
    };
    QHash<int, Bucket> buckets;
    for (int y = 0; y < kPaletteSamplePx; ++y) {
        for (int x = 0; x < kPaletteSamplePx; ++x) {
            const QColor color = ReferenceColorAt(item, QPointF(x + 0.5, y + 0.5) / kPaletteSamplePx);
            if (!color.isValid() || color.alpha() == 0) {
                continue;
            }
            const int key = (color.red() >> kPaletteBucketShift) << 8 | (color.green() >> kPaletteBucketShift) << 4 |
                            color.blue() >> kPaletteBucketShift;
            Bucket& bucket = buckets[key];
            ++bucket.seen;
            bucket.red += color.red();
            bucket.green += color.green();
            bucket.blue += color.blue();
        }
    }
    QList<Bucket> sorted = buckets.values();
    std::sort(sorted.begin(), sorted.end(), [](const Bucket& a, const Bucket& b) {
        return a.seen != b.seen ? a.seen > b.seen : a.red + a.green + a.blue < b.red + b.green + b.blue;
    });
    QList<QColor> palette;
    for (const Bucket& bucket : sorted) {
        const QColor color(bucket.red / bucket.seen, bucket.green / bucket.seen, bucket.blue / bucket.seen);
        const bool repeated = std::any_of(palette.begin(), palette.end(), [&color](const QColor& other) {
            return ColorDistance(color, other) < kPaletteApart;
        });
        if (!repeated) {
            palette.append(color);
        }
        if (palette.size() == count) {
            break;
        }
    }
    return palette;
}

void PaintReferenceLines(QPainter& painter, const ReferenceItem& item, const QRectF& area) {
    const auto at = [&area](const QPointF& uv) {
        return QPointF(area.x() + uv.x() * area.width(), area.y() + uv.y() * area.height());
    };
    const auto pen = [](const QColor& ink) {
        QPen line(ink, kLinePx);
        line.setCosmetic(true);   // a mesma grossura em qualquer zoom
        return line;
    };
    if (item.grid) {
        painter.setPen(pen(kGridInk));
        for (int i = 1; i < kGridParts; ++i) {
            const double part = static_cast<double>(i) / kGridParts;
            painter.drawLine(at({part, 0}), at({part, 1}));
            painter.drawLine(at({0, part}), at({1, part}));
        }
    }
    painter.setPen(pen(kLineInk));
    for (const QLineF& line : item.lines) {
        painter.drawLine(at(line.p1()), at(line.p2()));
    }
}

void PaintReference(QPainter& painter, const ReferenceItem& item) {
    const QSizeF size = item.Size();
    const QRectF area(QPointF(-size.width() / 2, -size.height() / 2), size);
    painter.save();
    painter.translate(item.center);
    painter.rotate(item.rotation_deg);
    painter.scale(item.scale, item.scale);
    if (item.IsNote()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(kNotePaper);
        painter.drawRoundedRect(area, kNoteCorner, kNoteCorner);
        painter.setPen(kNoteInk);
        painter.setFont(NoteFont());
        painter.drawText(area.adjusted(kNotePad, kNotePad, -kNotePad, -kNotePad), Qt::TextWordWrap, item.note);
    } else {
        painter.save();
        if (item.mirrored) {
            painter.scale(-1, 1);
        }
        painter.drawImage(area, item.Shown(), VisibleSource(item));
        painter.restore();
    }
    PaintReferenceLines(painter, item, area);
    painter.restore();
}

void PaintToned(QPainter& painter, const QRect& area, bool tones, const std::function<void(QPainter&)>& paint) {
    if (!tones || area.isEmpty()) {
        paint(painter);
        return;
    }
    const double ratio = painter.device()->devicePixelRatioF();
    QImage layer(area.size() * ratio, QImage::Format_ARGB32_Premultiplied);
    layer.setDevicePixelRatio(ratio);
    layer.fill(Qt::transparent);
    QPainter into(&layer);
    into.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    into.translate(-area.topLeft());
    paint(into);
    into.end();
    QImage toned = ToneImage(layer);
    toned.setDevicePixelRatio(ratio);
    painter.drawImage(area.topLeft(), toned);
}

void PaintReferenceCrop(QPainter& painter, const ReferenceItem& item, const QRectF& part) {
    const auto outline = [&item](const QRectF& uv) {
        QPolygonF corners;
        for (const QPointF& corner : {uv.topLeft(), uv.topRight(), uv.bottomRight(), uv.bottomLeft()}) {
            corners.append(ReferencePointAt(item, corner));
        }
        return corners;
    };
    const QPolygonF kept = outline(part.normalized());
    QPainterPath shade;
    shade.addPolygon(outline(QRectF(0, 0, 1, 1)));
    shade.addPolygon(kept);
    painter.fillPath(shade, QColor(0, 0, 0, kCropShadeAlpha));
    painter.setPen(Qt::white);
    painter.setBrush(Qt::NoBrush);
    painter.drawPolygon(kept);
}

} // namespace Draw
