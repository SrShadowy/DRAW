// ColorWheelWidget — pintura: amostras do cabeçalho, anel de matiz, quadrado saturação × valor e os
// formatos da F43 (triângulo, esfera cromática e barra lateral). Separado de color_wheel_widget.cpp
// (teto G5).
#include "color_wheel_widget.hpp"
#include "../common/ui_icons.hpp"
#include "../theme/project/workspace_widgets_theme.hpp"
#include <QConicalGradient>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Marca da cor: anel escuro por baixo e claro por cima, para aparecer sobre qualquer cor.
constexpr double kIndicatorDarkPenPx = 2.5;
constexpr double kIndicatorLightPenPx = 1.5;
constexpr double kRingIndicatorRadiusPx = 4.5;
constexpr double kAreaIndicatorRadiusPx = 4;
// Marca da barra lateral: retângulo que sobra para os lados da barra.
constexpr double kBarMarkerOverhangPx = 2;
constexpr double kBarMarkerHeightPx = 4;
// Lado da imagem do triângulo e da esfera (ampliada com suavização ao pintar).
constexpr int kShapeImageResolution = 128;
// Barra de matiz: uma parada a cada cor pura (vermelho, amarelo, verde, ciano, azul, magenta).
constexpr int kHueStopCount = 6;
constexpr int kHueStopDeg = 60;
constexpr int kFullChannel = 255;
// Marca da esfera cromática em cinza: a linha do topo, no raio do valor atual.
constexpr double kGrayscaleDiscAngleDeg = 90;

[[nodiscard]] QColor OutlineColor() {
    return ThemeColors::ToQColor(Theme::Active().colors.border.standard);
}

[[nodiscard]] QColor HsvColor(double hue_deg, double sat, double val) {
    const double hue = std::clamp(hue_deg / ColorWheelGeometry::kFullTurnDeg, double{0}, double{1});
    return QColor::fromHsvF(static_cast<float>(hue), static_cast<float>(sat), static_cast<float>(val));
}

// Centro do pixel `index` de uma imagem de `kShapeImageResolution`, levado para `[start, start + length]`.
[[nodiscard]] double PixelToArea(int index, double start, double length) {
    return start + (index + double{1} / 2) / kShapeImageResolution * length;
}

[[nodiscard]] QPainterPath TrianglePath(const ColorWheelGeometry::Triangle& triangle) {
    QPainterPath path;
    path.moveTo(triangle.hue);
    path.lineTo(triangle.white);
    path.lineTo(triangle.black);
    path.closeSubpath();
    return path;
}

void DrawClipped(QPainter& painter, const QPainterPath& clip, const QRectF& target, const QImage& image) {
    painter.save();
    painter.setClipPath(clip);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(target, image);
    painter.restore();
    painter.setPen(QPen(OutlineColor(), kIndicatorLightPenPx));
    painter.drawPath(clip);
}

} // namespace

void ColorWheelWidget::RegenerateSvCache() {
    if (std::abs(cached_hue_ - hue_) < 0.1f && !sv_image_cache_.isNull() &&
        sv_cache_grayscale_ == grayscale_) {
        return;
    }

    constexpr int RESOLUTION = 128;
    if (sv_image_cache_.size() != QSize(RESOLUTION, RESOLUTION)) {
        sv_image_cache_ = QImage(RESOLUTION, RESOLUTION, QImage::Format_RGB32);
    }

    float norm_hue = std::clamp(hue_ / 360.0f, 0.0f, 0.9999f);
    for (int y = 0; y < RESOLUTION; ++y) {
        float v = 1.0f - (static_cast<float>(y) / (RESOLUTION - 1));
        QRgb* scan = reinterpret_cast<QRgb*>(sv_image_cache_.scanLine(y));
        for (int x = 0; x < RESOLUTION; ++x) {
            if (grayscale_) {
                scan[x] = HsvColor(0, 0, v).rgb();
                continue;
            }
            float s = static_cast<float>(x) / (RESOLUTION - 1);
            scan[x] = QColor::fromHsvF(norm_hue, s, v).rgb();
        }
    }
    cached_hue_ = hue_;
    sv_cache_grayscale_ = grayscale_;
}

// Triângulo: depende da matiz. Esfera: depende do valor. A imagem cobre a caixa do formato; o
// recorte na pintura dá a borda.
void ColorWheelWidget::RegenerateShapeCache() {
    const bool is_triangle = (shape_ == ColorWheelShape::Triangle);
    const float key = grayscale_ ? static_cast<float>(0) : (is_triangle ? hue_ : val_);
    if (!shape_image_cache_.isNull() && shape_cache_shape_ == shape_ && shape_cache_key_ == key &&
        shape_cache_grayscale_ == grayscale_) {
        return;
    }
    if (shape_image_cache_.size() != QSize(kShapeImageResolution, kShapeImageResolution)) {
        shape_image_cache_ = QImage(kShapeImageResolution, kShapeImageResolution, QImage::Format_RGB32);
    }

    const ColorWheelGeometry::Layout layout = ShapeLayout();
    const QRectF area = is_triangle
        ? TrianglePath(layout.triangle).boundingRect()
        : QRectF(layout.disc_center.x() - layout.disc_radius, layout.disc_center.y() - layout.disc_radius,
                 layout.disc_radius * 2, layout.disc_radius * 2);
    for (int y = 0; y < kShapeImageResolution; ++y) {
        QRgb* scan = reinterpret_cast<QRgb*>(shape_image_cache_.scanLine(y));
        for (int x = 0; x < kShapeImageResolution; ++x) {
            const QPointF point(PixelToArea(x, area.left(), area.width()),
                                PixelToArea(y, area.top(), area.height()));
            double hue = hue_;
            double sat = 0;
            double val = val_;
            if (is_triangle) {
                ColorWheelGeometry::TriangleSatVal(layout.triangle, point, 0, sat, val);
                scan[x] = grayscale_ ? HsvColor(0, 0, val).rgb() : HsvColor(hue, sat, val).rgb();
            } else {
                ColorWheelGeometry::DiscHueSat(layout.disc_center, layout.disc_radius, point, hue_, hue, sat);
                scan[x] = grayscale_ ? HsvColor(0, 0, double{1} - sat).rgb() : HsvColor(hue, sat, val).rgb();
            }
        }
    }
    shape_cache_shape_ = shape_;
    shape_cache_key_ = key;
    shape_cache_grayscale_ = grayscale_;
}

void ColorWheelWidget::PaintColorChips(QPainter& painter) {
    QRectF s_chip = GetSecondaryChipBounds();
    const Color32 secondary = grayscale_ ? GrayscaleOf(secondary_color_) : secondary_color_;
    painter.fillRect(s_chip, QColor(secondary.r, secondary.g, secondary.b));
    painter.setPen(QPen((is_secondary_active_ && !is_transparent_active_) ? QColor(74, 144, 226) : QColor(30, 30, 30), 1.5));
    painter.drawRect(s_chip);

    QRectF p_chip = GetPrimaryChipBounds();
    const Color32 primary = grayscale_ ? GrayscaleOf(primary_color_) : primary_color_;
    painter.fillRect(p_chip, QColor(primary.r, primary.g, primary.b));
    painter.setPen(QPen((!is_secondary_active_ && !is_transparent_active_) ? QColor(74, 144, 226) : QColor(30, 30, 30), 1.5));
    painter.drawRect(p_chip);

    const QRect swap_btn = GetSwapButtonBounds().toAlignedRect();
    UiIcons::Swap(swap_btn.height()).paint(&painter, swap_btn);

    QRectF t_chip = GetTransparentChipBounds();
    static QPixmap chk;
    if (chk.isNull()) {
        chk = QPixmap(8, 8);
        QPainter cp(&chk);
        cp.fillRect(0, 0, 4, 4, QColor(200, 200, 200));
        cp.fillRect(4, 0, 4, 4, Qt::white);
        cp.fillRect(0, 4, 4, 4, Qt::white);
        cp.fillRect(4, 4, 4, 4, QColor(200, 200, 200));
    }
    painter.fillRect(t_chip, QBrush(chk));
    painter.setPen(QPen(is_transparent_active_ ? QColor(74, 144, 226) : QColor(40, 40, 40), 1.5));
    painter.drawRect(t_chip);
}

void ColorWheelWidget::PaintIndicator(QPainter& painter, const QPointF& at, double radius) {
    painter.setPen(QPen(Qt::black, kIndicatorDarkPenPx));
    painter.drawEllipse(at, radius, radius);
    painter.setPen(QPen(Qt::white, kIndicatorLightPenPx));
    painter.drawEllipse(at, radius, radius);
}

void ColorWheelWidget::PaintHueRing(QPainter& painter) {
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    float cx = layout.center.x();
    float cy = layout.center.y();
    float outer_r = layout.ring_outer;
    float inner_r = layout.ring_inner;

    QPainterPath ringPath;
    QPainterPath innerPath;
    ringPath.addEllipse(QPointF(cx, cy), outer_r, outer_r);
    innerPath.addEllipse(QPointF(cx, cy), inner_r, inner_r);
    if (grayscale_) {
        // Em cinza o anel também é o valor (topo branco, base preta), como o quadrado.
        QLinearGradient grad(layout.wheel.topLeft(), layout.wheel.bottomLeft());
        grad.setColorAt(0, HsvColor(0, 0, 1));
        grad.setColorAt(1, HsvColor(0, 0, 0));
        painter.fillPath(ringPath.subtracted(innerPath), grad);
    } else {
        QConicalGradient grad(cx, cy, 0.0);
        for (int deg = 0; deg <= 360; deg += 30) {
            grad.setColorAt(deg / 360.0, QColor::fromHsv(deg % 360, 255, 255));
        }
        painter.fillPath(ringPath.subtracted(innerPath), grad);
    }
    painter.setPen(QColor(30, 30, 30));
    painter.drawEllipse(QPointF(cx, cy), outer_r, outer_r);
    painter.drawEllipse(QPointF(cx, cy), inner_r, inner_r);

    if (!grayscale_) {
        PaintIndicator(painter, ColorWheelGeometry::SecondaryIndicator(layout, shape_, CurrentHsv()),
                       kRingIndicatorRadiusPx);
    }
}

void ColorWheelWidget::PaintSvSquare(QPainter& painter) {
    RegenerateSvCache();
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    QRectF sv_rect = layout.sv_rect;
    painter.drawImage(sv_rect, sv_image_cache_);
    painter.setPen(QPen(QColor(40, 40, 40), 1.5));
    painter.drawRect(sv_rect);

    const QPointF at = grayscale_
        ? QPointF(sv_rect.center().x(), sv_rect.top() + (double{1} - GrayValue01()) * sv_rect.height())
        : ColorWheelGeometry::MainIndicator(layout, shape_, CurrentHsv());
    PaintIndicator(painter, at, kAreaIndicatorRadiusPx);
}

void ColorWheelWidget::PaintTriangle(QPainter& painter) {
    RegenerateShapeCache();
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    const QPainterPath path = TrianglePath(layout.triangle);
    DrawClipped(painter, path, path.boundingRect(), shape_image_cache_);
    const QPointF at = grayscale_
        ? ColorWheelGeometry::MainIndicator(layout, shape_,
                                            ColorWheelGeometry::Hsv{0, double{1} / 2, GrayValue01()})
        : ColorWheelGeometry::MainIndicator(layout, shape_, CurrentHsv());
    PaintIndicator(painter, at, kAreaIndicatorRadiusPx);
}

void ColorWheelWidget::PaintDisc(QPainter& painter) {
    RegenerateShapeCache();
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    QPainterPath path;
    path.addEllipse(layout.disc_center, layout.disc_radius, layout.disc_radius);
    DrawClipped(painter, path, path.boundingRect(), shape_image_cache_);
    const QPointF at = grayscale_
        ? ColorWheelGeometry::DiscPoint(layout.disc_center, layout.disc_radius, kGrayscaleDiscAngleDeg,
                                        double{1} - GrayValue01())
        : ColorWheelGeometry::MainIndicator(layout, shape_, CurrentHsv());
    PaintIndicator(painter, at, kAreaIndicatorRadiusPx);
}

void ColorWheelWidget::PaintSideBar(QPainter& painter) {
    const ColorWheelGeometry::Layout layout = ShapeLayout();
    const QRectF& bar = layout.side_bar;
    QLinearGradient gradient(bar.topLeft(), bar.bottomLeft());
    if (grayscale_) {
        gradient.setColorAt(0, HsvColor(0, 0, 1));
        gradient.setColorAt(1, HsvColor(0, 0, 0));
    } else if (shape_ == ColorWheelShape::Square) {
        for (int stop = 0; stop <= kHueStopCount; ++stop) {
            gradient.setColorAt(static_cast<double>(stop) / kHueStopCount,
                                QColor::fromHsv((stop * kHueStopDeg) % (kHueStopCount * kHueStopDeg),
                                                kFullChannel, kFullChannel));
        }
    } else {
        gradient.setColorAt(0, HsvColor(hue_, sat_, 1));
        gradient.setColorAt(1, Qt::black);
    }
    painter.fillRect(bar, gradient);
    painter.setPen(QPen(OutlineColor(), kIndicatorLightPenPx));
    painter.drawRect(bar);

    const QPointF at = grayscale_
        ? QPointF(bar.center().x(), bar.top() + (double{1} - GrayValue01()) * bar.height())
        : ColorWheelGeometry::SecondaryIndicator(layout, shape_, CurrentHsv());
    const QRectF marker(bar.left() - kBarMarkerOverhangPx, at.y() - kBarMarkerHeightPx / 2,
                        bar.width() + kBarMarkerOverhangPx * 2, kBarMarkerHeightPx);
    painter.setPen(QPen(Qt::black, kIndicatorDarkPenPx));
    painter.drawRect(marker);
    painter.setPen(QPen(Qt::white, kIndicatorLightPenPx));
    painter.drawRect(marker);
}

void ColorWheelWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    PaintColorChips(painter);
    if (ColorWheelGeometry::HasHueRing(shape_)) {
        PaintHueRing(painter);
    }
    if (ColorWheelGeometry::HasSideBar(shape_)) {
        PaintSideBar(painter);
    }
    switch (shape_) {
        case ColorWheelShape::RingSquare:
        case ColorWheelShape::Square:
            PaintSvSquare(painter);
            break;
        case ColorWheelShape::Triangle:
            PaintTriangle(painter);
            break;
        case ColorWheelShape::Disc:
            PaintDisc(painter);
            break;
    }
}

} // namespace Draw
