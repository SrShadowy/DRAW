#include "stroke_auto_shape_detail.hpp"

#include <vector>

namespace Draw::AutoShapeDetail {

namespace {

// Cantos à mão saem arredondados ou passam do ponto: cada lado é reajustado só com os pontos do
// miolo dele (fora desta fração das pontas) e os cantos viram o cruzamento das retas.
constexpr double kSideTrimPercent = 15;
constexpr size_t kMinSidePoints = 3;
// Canto mais aberto que isto (graus) é "achatado": o polígono tem lados de menos (quadrilátero que é
// triângulo). Mais fechado que kMinCornerDeg é uma ponta fina demais para ser intenção.
constexpr double kMaxCornerDeg = 160;
constexpr double kMinCornerDeg = 15;

// Fecho convexo (cadeia monótona), em sentido anti-horário.
std::vector<Vec2> ConvexHull(std::vector<Vec2> pts) {
    std::sort(pts.begin(), pts.end(), [](Vec2 a, Vec2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    std::vector<Vec2> hull(pts.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && Cross(hull[k - 1] - hull[k - 2], pts[i] - hull[k - 2]) <= 0) {
            --k;
        }
        hull[k++] = pts[i];
    }
    for (size_t i = pts.size() - 1, lower = k + 1; i > 0; --i) {
        while (k >= lower && Cross(hull[k - 1] - hull[k - 2], pts[i - 1] - hull[k - 2]) <= 0) {
            --k;
        }
        hull[k++] = pts[i - 1];
    }
    hull.resize(k > 1 ? k - 1 : k);
    return hull;
}

double TriangleArea(Vec2 a, Vec2 b, Vec2 c) noexcept {
    return std::abs(Cross(b - a, c - a)) / 2;
}

// Maior triângulo com vértices no fecho (anti-horário, na ordem do fecho).
std::vector<Vec2> LargestTriangle(const std::vector<Vec2>& hull) {
    std::vector<Vec2> best;
    double best_area = -1;
    for (size_t i = 0; i < hull.size(); ++i) {
        for (size_t j = i + 1; j < hull.size(); ++j) {
            for (size_t k = j + 1; k < hull.size(); ++k) {
                const double area = TriangleArea(hull[i], hull[j], hull[k]);
                if (area > best_area) {
                    best_area = area;
                    best = {hull[i], hull[j], hull[k]};
                }
            }
        }
    }
    return best;
}

// Maior quadrilátero com vértices no fecho: para cada diagonal (i, k), o melhor vértice de cada lado
// dela (as duas metades são independentes). O(h³), ordem do fecho = anti-horário.
std::vector<Vec2> LargestQuadrilateral(const std::vector<Vec2>& hull) {
    const size_t h = hull.size();
    std::vector<Vec2> best;
    double best_area = -1;
    for (size_t i = 0; i < h; ++i) {
        for (size_t k = i + 2; k < h; ++k) {
            double left = -1;
            double right = -1;
            size_t best_j = i;
            size_t best_l = k;
            for (size_t j = i + 1; j < k; ++j) {
                const double area = TriangleArea(hull[i], hull[j], hull[k]);
                if (area > left) {
                    left = area;
                    best_j = j;
                }
            }
            for (size_t l = k + 1; l < h + i; ++l) {
                const double area = TriangleArea(hull[i], hull[k], hull[l % h]);
                if (area > right) {
                    right = area;
                    best_l = l % h;
                }
            }
            if (right >= 0 && left + right > best_area) {
                best_area = left + right;
                best = {hull[i], hull[best_j], hull[k], hull[best_l]};
            }
        }
    }
    return best;
}

struct Line {
    Vec2 point;
    Vec2 dir;
};

// Reta pelos pontos (eixo principal); sem pontos suficientes, a do próprio lado.
Line FitLine(const std::vector<Vec2>& pts, Vec2 a, Vec2 b) {
    if (pts.size() < kMinSidePoints) {
        return {a, b - a};
    }
    Vec2 mean(0, 0);
    for (const Vec2& p : pts) {
        mean = mean + p;
    }
    mean = mean / static_cast<double>(pts.size());
    double sxx = 0;
    double sxy = 0;
    double syy = 0;
    for (const Vec2& p : pts) {
        const Vec2 d = p - mean;
        sxx += d.x * d.x;
        sxy += d.x * d.y;
        syy += d.y * d.y;
    }
    const double angle = std::atan2(2 * sxy, sxx - syy) / 2;
    return {mean, Vec2(std::cos(angle), std::sin(angle))};
}

bool Intersect(const Line& l1, const Line& l2, Vec2& out) {
    const double denom = Cross(l1.dir, l2.dir);
    if (std::abs(denom) < 1e-9) {
        return false;
    }
    out = l1.point + l1.dir * (Cross(l2.point - l1.point, l2.dir) / denom);
    return true;
}

size_t NearestSide(Vec2 p, const std::vector<Vec2>& corners) {
    const size_t n = corners.size();
    size_t nearest = 0;
    double best = HUGE_VAL;
    for (size_t s = 0; s < n; ++s) {
        const double d = SegmentDistance(p, corners[s], corners[(s + 1) % n]);
        if (d < best) {
            best = d;
            nearest = s;
        }
    }
    return nearest;
}

std::vector<Vec2> RefineCorners(std::span<const Vec2> pts, const std::vector<Vec2>& rough) {
    const size_t n = rough.size();
    std::vector<std::vector<Vec2>> sides(n);
    for (const Vec2& p : pts) {
        const size_t s = NearestSide(p, rough);
        const Vec2 a = rough[s];
        const Vec2 b = rough[(s + 1) % n];
        const double len2 = (b - a).LengthSquared();
        const double t = len2 > 0 ? Dot(p - a, b - a) / len2 : 0;
        if (t > Ratio(kSideTrimPercent) && t < 1 - Ratio(kSideTrimPercent)) {
            sides[s].push_back(p);
        }
    }
    std::vector<Line> lines(n);
    for (size_t s = 0; s < n; ++s) {
        lines[s] = FitLine(sides[s], rough[s], rough[(s + 1) % n]);
    }
    std::vector<Vec2> refined = rough;
    for (size_t s = 0; s < n; ++s) {
        Vec2 corner;
        // O canto s fica entre o lado s - 1 e o lado s.
        if (Intersect(lines[(s + n - 1) % n], lines[s], corner)) {
            refined[s] = corner;
        }
    }
    return refined;
}

// Ângulo interno de cada canto, em graus; falso se algum foge da faixa (achatado ou fino demais).
bool CornersAreClean(const std::vector<Vec2>& corners) {
    const size_t n = corners.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec2 u = corners[(i + n - 1) % n] - corners[i];
        const Vec2 v = corners[(i + 1) % n] - corners[i];
        const double lens = u.Length() * v.Length();
        if (lens <= 0) {
            return false;
        }
        const double deg = std::acos(std::clamp<double>(Dot(u, v) / lens, -1, 1)) * kDegPerHalfTurn / std::numbers::pi;
        if (deg > kMaxCornerDeg || deg < kMinCornerDeg) {
            return false;
        }
    }
    return true;
}

// Lado quase no eixo: gira o polígono em volta do centro até ele ficar exatamente no eixo.
void SnapToAxis(std::vector<Vec2>& corners) {
    const size_t n = corners.size();
    double best_delta = HUGE_VAL;
    Vec2 center(0, 0);
    for (size_t s = 0; s < n; ++s) {
        const Vec2 d = corners[(s + 1) % n] - corners[s];
        const double deg = std::atan2(d.y, d.x) * kDegPerHalfTurn / std::numbers::pi;
        const double to_axis = deg - std::round(deg / (kDegPerHalfTurn / 2)) * (kDegPerHalfTurn / 2);
        if (std::abs(to_axis) < std::abs(best_delta)) {
            best_delta = to_axis;
        }
        center = center + corners[s];
    }
    if (std::abs(best_delta) > kAxisSnapDeg) {
        return;
    }
    center = center / static_cast<double>(n);
    const double rad = -DegToRadians(best_delta);
    for (Vec2& c : corners) {
        const Vec2 d = c - center;
        c = center + Vec2(d.x * std::cos(rad) - d.y * std::sin(rad), d.x * std::sin(rad) + d.y * std::cos(rad));
    }
}

double MeanBoundaryDistance(std::span<const Vec2> pts, const std::vector<Vec2>& corners) {
    double sum = 0;
    for (const Vec2& p : pts) {
        const size_t s = NearestSide(p, corners);
        sum += SegmentDistance(p, corners[s], corners[(s + 1) % corners.size()]);
    }
    return sum / static_cast<double>(pts.size());
}

double SignedPolygonArea(const std::vector<Vec2>& corners) noexcept {
    double area = 0;
    for (size_t i = 0; i < corners.size(); ++i) {
        area += Cross(corners[i], corners[(i + 1) % corners.size()]);
    }
    return area / 2;
}

} // namespace

PolygonFit FitPolygon(std::span<const Vec2> pts, size_t sides) {
    PolygonFit fit;
    const std::vector<Vec2> hull = ConvexHull(std::vector<Vec2>(pts.begin(), pts.end()));
    if (hull.size() < sides) {
        return fit;
    }
    const std::vector<Vec2> rough = (sides == 3) ? LargestTriangle(hull) : LargestQuadrilateral(hull);
    if (rough.size() != sides) {
        return fit;
    }
    std::vector<Vec2> corners = RefineCorners(pts, rough);
    if (SignedPolygonArea(corners) < 0) {
        std::reverse(corners.begin(), corners.end());   // anti-horário
    }
    if (!CornersAreClean(corners)) {
        return fit;
    }
    SnapToAxis(corners);
    fit.ok = true;
    fit.error_px = MeanBoundaryDistance(pts, corners);
    fit.corners = std::move(corners);
    return fit;
}

} // namespace Draw::AutoShapeDetail
