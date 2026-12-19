#include "transform_geometry.hpp"
#include "transform_overlay.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

constexpr double kRotateSnapStepDegrees = 15.0;
constexpr double kMinTransformDeterminant = 0.001;
constexpr double kMinScaleDenominator = 1e-6;
constexpr double kPastedViewportFitRatio = 0.85;
constexpr double kMinPastedTargetPixels = 10.0;

QPointF ComputeQuadCenter(const QPointF corners[4]) noexcept {
    return (corners[0] + corners[1] + corners[2] + corners[3]) * 0.25;
}

void RotateQuadAroundCenter(const QPointF src[4], QPointF dst[4], QPointF center, double rad) noexcept {
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    for (int i = 0; i < 4; ++i) {
        const double rx = src[i].x() - center.x();
        const double ry = src[i].y() - center.y();
        dst[i] = QPointF(center.x() + rx * c - ry * s, center.y() + rx * s + ry * c);
    }
}

bool DragSkewOrDistort(TransformHandle handle,
                       const QPointF drag_start_corners[4],
                       double dx,
                       double dy,
                       QPointF corners[4],
                       bool& is_distorted) {
    is_distorted = true;
    const int corner_idx = TransformOverlay::GetCornerIndex(handle);
    if (corner_idx >= 0) {
        corners[corner_idx] = drag_start_corners[corner_idx] + QPointF(dx, dy);
        return true;
    }

    auto [e1, e2] = TransformOverlay::GetEdgeIndices(handle);
    if (e1 >= 0) {
        const QPointF edge_dir = drag_start_corners[e2] - drag_start_corners[e1];
        const double len = std::hypot(edge_dir.x(), edge_dir.y());
        if (len > kMinTransformDeterminant) {
            const QPointF u = edge_dir / len;
            const double proj = dx * u.x() + dy * u.y();
            corners[e1] = drag_start_corners[e1] + u * proj;
            corners[e2] = drag_start_corners[e2] + u * proj;
        }
        return true;
    }
    return true;
}

bool DragCornerScale(int corner_idx,
                     const QPointF drag_start_corners[4],
                     double dx,
                     double dy,
                     bool keep_aspect,
                     QRectF& dst_rect,
                     QPointF corners[4],
                     bool& is_distorted) {
    const int a_idx = (corner_idx + 2) % 4;
    const int adj1 = (corner_idx + 3) % 4;
    const int adj2 = (corner_idx + 1) % 4;

    const QPointF anchor = drag_start_corners[a_idx];
    const QPointF v1 = drag_start_corners[adj1] - anchor;
    const QPointF v2 = drag_start_corners[adj2] - anchor;
    const double det = v1.x() * v2.y() - v1.y() * v2.x();
    if (std::abs(det) <= kMinTransformDeterminant) {
        return false;
    }

    const QPointF d_start = drag_start_corners[corner_idx] - anchor;
    const double c1_start = (d_start.x() * v2.y() - d_start.y() * v2.x()) / det;
    const double c2_start = (v1.x() * d_start.y() - v1.y() * d_start.x()) / det;

    const QPointF cur_d = (drag_start_corners[corner_idx] + QPointF(dx, dy)) - anchor;
    double c1 = (cur_d.x() * v2.y() - cur_d.y() * v2.x()) / det;
    double c2 = (v1.x() * cur_d.y() - v1.y() * cur_d.x()) / det;

    double r1 = (std::abs(c1_start) > kMinScaleDenominator) ? (c1 / c1_start) : 1.0;
    double r2 = (std::abs(c2_start) > kMinScaleDenominator) ? (c2 / c2_start) : 1.0;

    if (keep_aspect) {
        // Escala única = projeção do canto arrastado na diagonal que sai da âncora. Acompanha o
        // cursor sem pular entre os eixos (escolher o eixo que mais variou dava saltos).
        const double diag_len_sq = d_start.x() * d_start.x() + d_start.y() * d_start.y();
        if (diag_len_sq <= kMinScaleDenominator) {
            return false;
        }
        const double s = (cur_d.x() * d_start.x() + cur_d.y() * d_start.y()) / diag_len_sq;
        r1 = s;
        r2 = s;
        c1 = r1 * c1_start;
        c2 = r2 * c2_start;
    }

    corners[a_idx] = anchor;
    corners[adj1] = anchor + v1 * r1;
    corners[adj2] = anchor + v2 * r2;
    corners[corner_idx] = anchor + v1 * c1 + v2 * c2;
    dst_rect = QRectF(corners[0], corners[2]).normalized();
    // Passou pela âncora: a escala ficou negativa e o quadro virou do avesso. O conteúdo tem de
    // seguir a matriz do quadro (o caminho rápido de `scaled` não espelha).
    is_distorted = is_distorted || r1 <= 0 || r2 <= 0;
    return true;
}

// Alça lateral com Shift: o quadro inteiro escala por igual em volta do meio da borda oposta,
// então a outra dimensão acompanha e a proporção não quebra.
void ScaleQuadAboutPoint(const QPointF src[4], QPointF dst[4], QPointF pivot, double s) noexcept {
    for (int i = 0; i < 4; ++i) {
        dst[i] = pivot + (src[i] - pivot) * s;
    }
}

bool DragEdgeScale(TransformHandle handle,
                   const QPointF drag_start_corners[4],
                   double dx,
                   double dy,
                   bool keep_aspect,
                   QRectF& dst_rect,
                   QPointF corners[4],
                   bool& is_distorted) {
    auto [m1, m2] = TransformOverlay::GetEdgeIndices(handle);
    if (m1 < 0) {
        return false;
    }

    QPointF dir(0, 0);
    if (handle == TransformHandle::Top) {
        dir = drag_start_corners[0] - drag_start_corners[3];
    } else if (handle == TransformHandle::Bottom) {
        dir = drag_start_corners[3] - drag_start_corners[0];
    } else if (handle == TransformHandle::Right) {
        dir = drag_start_corners[1] - drag_start_corners[0];
    } else if (handle == TransformHandle::Left) {
        dir = drag_start_corners[0] - drag_start_corners[1];
    }

    const double len = std::hypot(dir.x(), dir.y());
    if (len <= kMinTransformDeterminant) {
        return false;
    }

    const QPointF u = dir / len;
    const double proj = dx * u.x() + dy * u.y();
    // Quanto a borda andou, em relação ao tamanho dela: negativo = cruzou a borda oposta.
    const double factor = (len + proj) / len;
    if (keep_aspect) {
        const QPointF moved_mid = (drag_start_corners[m1] + drag_start_corners[m2]) * 0.5;
        const QPointF pivot = moved_mid - dir;   // meio da borda oposta
        ScaleQuadAboutPoint(drag_start_corners, corners, pivot, factor);
    } else {
        corners[m1] = drag_start_corners[m1] + u * proj;
        corners[m2] = drag_start_corners[m2] + u * proj;
    }
    dst_rect = QRectF(corners[0], corners[2]).normalized();
    // Borda cruzada: o quadro virou (espelho, ou 180° com Shift) e o conteúdo segue a matriz.
    is_distorted = is_distorted || factor <= 0;
    return true;
}

} // namespace

void ApplyTransformRotation(QPointF corners[4], double deg) {
    const QPointF center = ComputeQuadCenter(corners);
    RotateQuadAroundCenter(corners, corners, center, DegToRad(deg));
}

void FlipTransformHorizontal(QPointF corners[4]) {
    std::swap(corners[0], corners[1]);
    std::swap(corners[3], corners[2]);
}

void FlipTransformVertical(QPointF corners[4]) {
    std::swap(corners[0], corners[3]);
    std::swap(corners[1], corners[2]);
}

QRectF ComputePastedInitialRect(int canvas_w, int canvas_h, const RectI& src_rect, int sw, int sh) {
    const double max_target_w = std::max(kMinPastedTargetPixels, canvas_w * kPastedViewportFitRatio);
    const double max_target_h = std::max(kMinPastedTargetPixels, canvas_h * kPastedViewportFitRatio);
    if (sw > max_target_w || sh > max_target_h) {
        const double scale = std::min(max_target_w / sw, max_target_h / sh);
        const double fit_w = sw * scale;
        const double fit_h = sh * scale;
        const double fit_x = (canvas_w - fit_w) * 0.5;
        const double fit_y = (canvas_h - fit_h) * 0.5;
        return QRectF(fit_x, fit_y, fit_w, fit_h);
    }
    return QRectF(src_rect.x0, src_rect.y0, sw, sh);
}

bool ApplyTransformDrag(TransformMode mode,
                        TransformHandle handle,
                        const Vec2& drag_start_pos,
                        const QRectF& drag_start_rect,
                        const QPointF drag_start_corners[4],
                        Vec2 canvas_pos,
                        bool keep_aspect,
                        bool ctrl_held,
                        QRectF& dst_rect,
                        QPointF corners[4],
                        bool& is_distorted) {
    const double dx = canvas_pos.x - drag_start_pos.x;
    const double dy = canvas_pos.y - drag_start_pos.y;

    if (handle == TransformHandle::Move) {
        for (int i = 0; i < 4; ++i) {
            corners[i] = drag_start_corners[i] + QPointF(dx, dy);
        }
        dst_rect = drag_start_rect.translated(dx, dy);
        return true;
    }

    if (handle == TransformHandle::Rotate) {
        is_distorted = true;
        const QPointF ctr = ComputeQuadCenter(drag_start_corners);
        const double a0 = std::atan2(drag_start_pos.y - ctr.y(), drag_start_pos.x - ctr.x());
        const double a1 = std::atan2(canvas_pos.y - ctr.y(), canvas_pos.x - ctr.x());
        double angle = a1 - a0;
        if (keep_aspect) {
            angle = DegToRad(std::round(RadToDeg(angle) / kRotateSnapStepDegrees) * kRotateSnapStepDegrees);
        }
        RotateQuadAroundCenter(drag_start_corners, corners, ctr, angle);
        return true;
    }

    if (mode == TransformMode::Skew || ctrl_held) {
        return DragSkewOrDistort(handle, drag_start_corners, dx, dy, corners, is_distorted);
    }

    const int corner_idx = TransformOverlay::GetCornerIndex(handle);
    if (corner_idx >= 0 && DragCornerScale(corner_idx, drag_start_corners, dx, dy, keep_aspect, dst_rect, corners, is_distorted)) {
        return true;
    }

    if (DragEdgeScale(handle, drag_start_corners, dx, dy, keep_aspect, dst_rect, corners, is_distorted)) {
        return true;
    }

    return true;
}

} // namespace Draw
