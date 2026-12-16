#include "polygon_coverage.hpp"
#include <algorithm>
#include <cmath>

namespace Draw {

namespace {

// Centro de cada subamostra: (2·s + 1) / (2·subamostras) da altura da linha.
constexpr int32_t kSubrowHalfSteps = 2 * kPolygonCoverageSubrows;
constexpr double kCoverageMax = 255;

} // namespace

PolygonCoverage::PolygonCoverage(const std::vector<Vec2>& points, const RectI& clip) {
    constexpr size_t kMinPoints = 3;
    if (points.size() < kMinPoints || clip.IsEmpty()) {
        return;
    }
    double min_x = points.front().x;
    double max_x = min_x;
    double min_y = points.front().y;
    double max_y = min_y;
    const size_t n = points.size();
    edges_.reserve(n);
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        edges_.push_back(Edge{points[j], points[i]});
        min_x = std::min(min_x, points[i].x);
        max_x = std::max(max_x, points[i].x);
        min_y = std::min(min_y, points[i].y);
        max_y = std::max(max_y, points[i].y);
    }
    const RectI box(static_cast<int32_t>(std::floor(min_x)), static_cast<int32_t>(std::floor(min_y)),
                    static_cast<int32_t>(std::ceil(max_x)), static_cast<int32_t>(std::ceil(max_y)));
    bounds_ = RectI(std::max(box.x0, clip.x0), std::max(box.y0, clip.y0),
                    std::min(box.x1, clip.x1), std::min(box.y1, clip.y1));
    if (bounds_.IsEmpty()) {
        bounds_ = RectI();
        edges_.clear();
        return;
    }
    IndexEdgesByRow();
}

// Linhas [first, last] de Bounds() que a aresta pode cruzar (vazio se nenhuma).
bool PolygonCoverage::EdgeRows(const Edge& e, int32_t& first, int32_t& last) const noexcept {
    const double lo = std::min(e.a.y, e.b.y);
    const double hi = std::max(e.a.y, e.b.y);
    first = std::max(bounds_.y0, static_cast<int32_t>(std::floor(lo)));
    last = std::min(bounds_.y1 - 1, static_cast<int32_t>(std::floor(hi)));
    return lo < hi && first <= last;
}

void PolygonCoverage::IndexEdgesByRow() {
    const size_t rows = static_cast<size_t>(bounds_.Height());
    row_start_.assign(rows + 1, 0);
    int32_t first = 0;
    int32_t last = 0;
    for (const Edge& e : edges_) {
        if (EdgeRows(e, first, last)) {
            for (int32_t y = first; y <= last; ++y) {
                ++row_start_[static_cast<size_t>(y - bounds_.y0) + 1];
            }
        }
    }
    for (size_t r = 0; r < rows; ++r) {
        row_start_[r + 1] += row_start_[r];
    }
    row_edges_.resize(row_start_[rows]);
    std::vector<uint32_t> fill(row_start_.begin(), row_start_.end() - 1);
    for (size_t i = 0; i < edges_.size(); ++i) {
        if (EdgeRows(edges_[i], first, last)) {
            for (int32_t y = first; y <= last; ++y) {
                row_edges_[fill[static_cast<size_t>(y - bounds_.y0)]++] = static_cast<uint32_t>(i);
            }
        }
    }
}

void PolygonCoverage::Row(int32_t y, std::vector<uint8_t>& row) const {
    const int32_t width = bounds_.Width();
    row.assign(static_cast<size_t>(std::max(0, width)), 0);
    if (width <= 0 || y < bounds_.y0 || y >= bounds_.y1) {
        return;
    }
    // `partial`: a fração dos pixels das pontas de cada trecho; `full`: diferença acumulada dos pixels
    // inteiros no meio (um trecho largo custa O(1), não O(largura)).
    std::vector<double> partial(static_cast<size_t>(width), 0);
    std::vector<int32_t> full(static_cast<size_t>(width) + 1, 0);
    std::vector<double> crossings;
    const size_t r = static_cast<size_t>(y - bounds_.y0);
    const uint32_t edge_begin = row_start_[r];
    const uint32_t edge_end = row_start_[r + 1];
    const double left = bounds_.x0;
    const double right = bounds_.x1;
    for (int32_t s = 0; s < kPolygonCoverageSubrows; ++s) {
        const double sy = y + static_cast<double>(2 * s + 1) / kSubrowHalfSteps;
        crossings.clear();
        for (uint32_t k = edge_begin; k < edge_end; ++k) {
            const Edge& e = edges_[row_edges_[k]];
            if ((e.b.y < sy && e.a.y >= sy) || (e.a.y < sy && e.b.y >= sy)) {
                crossings.push_back(e.b.x + (sy - e.b.y) / (e.a.y - e.b.y) * (e.a.x - e.b.x));
            }
        }
        std::sort(crossings.begin(), crossings.end());
        for (size_t k = 0; k + 1 < crossings.size(); k += 2) {
            const double a = std::clamp(crossings[k], left, right) - left;
            const double b = std::clamp(crossings[k + 1], left, right) - left;
            if (b <= a) {
                continue;
            }
            const int32_t ia = static_cast<int32_t>(std::floor(a));
            const int32_t ib = static_cast<int32_t>(std::floor(b));
            if (ia == ib) {
                partial[static_cast<size_t>(ia)] += b - a;
                continue;
            }
            partial[static_cast<size_t>(ia)] += (ia + 1) - a;
            if (ib < width) {
                partial[static_cast<size_t>(ib)] += b - ib;
            }
            full[static_cast<size_t>(ia) + 1] += 1;
            full[static_cast<size_t>(ib)] -= 1;
        }
    }
    int32_t running = 0;
    for (int32_t i = 0; i < width; ++i) {
        running += full[static_cast<size_t>(i)];
        const double covered = (running + partial[static_cast<size_t>(i)]) / kPolygonCoverageSubrows;
        const double value = std::min(kCoverageMax, std::round(covered * kCoverageMax));
        row[static_cast<size_t>(i)] = static_cast<uint8_t>(std::max<double>(0, value));
    }
}

} // namespace Draw
