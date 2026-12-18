#include "smudge_source.hpp"
#include <algorithm>
#include <cmath>
#include <thread>

namespace Draw {

namespace {

constexpr float kChannelMax = 255.0f;

// Atualizar a amostra em paralelo so compensa em dedo gigante. Medido (24 threads logicas, us/carimbo,
// serial -> paralelo): 256 px 554 -> 498; 600 px 1657 -> 1151; 1000 px 3547 -> 2231. Com o time
// padrao do OpenMP (todas as threads) um dedo de 64-200 px ficava 4x mais lento que o serial e, no
// Windows/Wine, o processo nao terminava ao sair.
constexpr int32_t kParallelUpdateMinSize = 512;
constexpr int kMaxUpdateThreads = 8;
// Máquina de 2 threads usa as duas: quem chama trabalha junto e espera o fim, então com hw − 1 a
// atualização rodava em uma só. Medido em 2026-12-09 (dedo 600 px, ms por carimbo, rodadas
// intercaladas): 2 threads 7,36 -> 6,48. Acima disso contar todas não ajuda (4 núcleos 5,62 -> 5,84;
// 4 núcleos/8 threads 5,23 -> 5,34): a atualização é limitada por memória, então fica hw − 1.
constexpr unsigned int kAllThreadsUpTo = 2;

[[nodiscard]] int UpdateThreadCount() noexcept {
    static const int count = []() {
        const unsigned int hardware = std::max(std::thread::hardware_concurrency(), 1u);
        const int usable = static_cast<int>((hardware > kAllThreadsUpTo) ? hardware - 1 : hardware);
        return std::min(usable, kMaxUpdateThreads);
    }();
    return count;
}

SmudgeInk Premultiply(Color32 c) noexcept {
    const float pa = static_cast<float>(c.a) / kChannelMax;
    return SmudgeInk{c.r * pa, c.g * pa, c.b * pa, static_cast<float>(c.a)};
}

// Um eixo do BilinearTap. Posição em células = (2p + 1 − step) / (2·step): o centro da célula i dá
// exatamente i. Antes do primeiro centro e depois do último, repete a célula da borda.
void TapAxis(int32_t p, int32_t step, int32_t cells, int32_t& i0, int32_t& i1, float& t) noexcept {
    const int32_t num = 2 * p + 1 - step;
    const int32_t den = 2 * step;
    t = {};
    if (num <= 0) {
        i0 = 0;
        i1 = 0;
        return;
    }
    i0 = num / den;
    if (i0 >= cells - 1) {
        i0 = cells - 1;
        i1 = i0;
        return;
    }
    i1 = i0 + 1;
    t = static_cast<float>(num % den) / static_cast<float>(den);
}

} // namespace

SmudgePatchGrid SmudgePatchGrid::ForExtent(int32_t extent) noexcept {
    SmudgePatchGrid grid;
    const int32_t side = std::max(1, extent);
    grid.step = (side + kSmudgePatchMaxCells - 1) / kSmudgePatchMaxCells;
    grid.cells = (side + grid.step - 1) / grid.step;
    return grid;
}

BilinearRow BilinearTap::RowAt(int32_t py, int32_t step, int32_t cells) noexcept {
    BilinearRow out;
    int32_t r0 = 0;
    int32_t r1 = 0;
    TapAxis(py, step, cells, r0, r1, out.ty);
    const size_t n = static_cast<size_t>(cells);
    out.row0_offset = static_cast<size_t>(r0) * n;
    out.row1_offset = static_cast<size_t>(r1) * n;
    return out;
}

BilinearTap BilinearTap::ColAt(int32_t px, const BilinearRow& row, int32_t step, int32_t cells) noexcept {
    BilinearTap tap;
    int32_t col0 = 0;
    int32_t col1 = 0;
    TapAxis(px, step, cells, col0, col1, tap.tx);
    tap.ty = row.ty;
    tap.i00 = row.row0_offset + static_cast<size_t>(col0);
    tap.i01 = row.row0_offset + static_cast<size_t>(col1);
    tap.i10 = row.row1_offset + static_cast<size_t>(col0);
    tap.i11 = row.row1_offset + static_cast<size_t>(col1);
    return tap;
}

BilinearTap BilinearTap::At(int32_t px, int32_t py, int32_t step, int32_t cells) noexcept {
    return ColAt(px, RowAt(py, step, cells), step, cells);
}

SmudgeOutsideCells SmudgeOutsideCells::Columns(int32_t patch_x0, int32_t step, int32_t cells,
                                               int32_t canvas_w) noexcept {
    SmudgeOutsideCells out;
    // A célula ci cobre os pixels [patch_x0 + ci·step, patch_x0 + (ci + 1)·step).
    out.left_end = (patch_x0 < 0) ? std::min(cells, -patch_x0 / step) : 0;
    const int32_t to_right_edge = std::max(0, canvas_w - patch_x0);
    out.right_begin = std::min(cells, (to_right_edge + step - 1) / step);
    return out;
}

int SmudgeOutsideCells::RowEdge(int32_t patch_y0, int32_t step, int32_t cell_row, int32_t canvas_h) noexcept {
    constexpr int kAbove = 1;
    constexpr int kBelow = 2;
    const int32_t first = patch_y0 + cell_row * step;
    if (first + step - 1 <= 0) {
        return kAbove;
    }
    return (first >= canvas_h - 1) ? kBelow : 0;
}

int32_t FloorDivTile(int32_t v) noexcept {
    return (v >= 0) ? (v / Tile::SIZE) : -((-v + Tile::SIZE - 1) / Tile::SIZE);
}

SmudgeTileView SmudgeTileView::Resolve(const SparseGrid& grid,
                                       int32_t x0, int32_t y0,
                                       int32_t x1, int32_t y1) {
    SmudgeTileView view;
    if (x1 < x0 || y1 < y0) {
        return view;
    }
    view.min_tx = FloorDivTile(x0);
    view.min_ty = FloorDivTile(y0);
    const int32_t max_tx = FloorDivTile(x1);
    const int32_t max_ty = FloorDivTile(y1);
    view.cols = max_tx - view.min_tx + 1;
    view.rows = max_ty - view.min_ty + 1;
    view.data.resize(static_cast<size_t>(view.cols) * view.rows, nullptr);

    for (int32_t ty = view.min_ty; ty <= max_ty; ++ty) {
        for (int32_t tx = view.min_tx; tx <= max_tx; ++tx) {
            const Tile* tile = grid.GetTile(tx, ty);
            const size_t idx = static_cast<size_t>(ty - view.min_ty) * view.cols +
                               static_cast<size_t>(tx - view.min_tx);
            view.data[idx] = tile ? tile->Data() : nullptr;
        }
    }
    return view;
}

Color32 SmudgeTileView::At(int32_t x, int32_t y) const noexcept {
    const int32_t tx = FloorDivTile(x);
    const int32_t ty = FloorDivTile(y);
    const int32_t cx = tx - min_tx;
    const int32_t cy = ty - min_ty;
    if (cx < 0 || cy < 0 || cx >= cols || cy >= rows) {
        return Color32::Transparent();
    }
    const Color32* tile_data = data[static_cast<size_t>(cy) * cols + cx];
    if (!tile_data) {
        return Color32::Transparent();
    }
    const int32_t lx = x - tx * Tile::SIZE;
    const int32_t ly = y - ty * Tile::SIZE;
    return tile_data[static_cast<size_t>(ly) * Tile::SIZE + lx];
}

void SmudgeTileView::CopyClampedRow(int32_t y, int32_t x0, int32_t count, int32_t canvas_w,
                                    Color32* out) const noexcept {
    int32_t i = 0;
    if (x0 < 0) {
        i = std::min(count, -x0);
        std::fill_n(out, i, At(0, y));
    }

    const int32_t ty = FloorDivTile(y);
    const int32_t cy = ty - min_ty;
    const size_t tile_row_base = static_cast<size_t>(y - ty * Tile::SIZE) * Tile::SIZE;
    const int32_t mid_end = std::min(count, canvas_w - x0);
    while (i < mid_end) {
        const int32_t px = x0 + i;
        const int32_t tx = FloorDivTile(px);
        const int32_t lx = px - tx * Tile::SIZE;
        const int32_t span = std::min(mid_end - i, Tile::SIZE - lx);
        const int32_t cx = tx - min_tx;
        const bool inside = (cx >= 0 && cy >= 0 && cx < cols && cy < rows);
        const Color32* tile_data = inside ? data[static_cast<size_t>(cy) * cols + cx] : nullptr;
        if (tile_data) {
            std::copy_n(tile_data + tile_row_base + lx, span, out + i);
        } else {
            std::fill_n(out + i, span, Color32::Transparent());
        }
        i += span;
    }

    if (i < count) {
        std::fill_n(out + i, count - i, At(canvas_w - 1, y));
    }
}

void SmudgeAccumulator::Update(const SparseGrid& grid, Vec2 center, int32_t extent,
                               int32_t canvas_w, int32_t canvas_h, double keep) {
    if (!ready_) {
        grid_ = SmudgePatchGrid::ForExtent(extent);
        size_ = grid_.PixelSide();
        cells_.assign(static_cast<size_t>(grid_.cells) * grid_.cells, SmudgeInk{});
    }
    x0_ = static_cast<int32_t>(std::floor(center.x)) - size_ / 2;
    y0_ = static_cast<int32_t>(std::floor(center.y)) - size_ / 2;
    if (canvas_w <= 0 || canvas_h <= 0) {
        return;
    }

    // Fora do canvas amostra a borda mais proxima (o dedo nao "puxa vazio" do lado de fora).
    const int32_t sx0 = std::clamp(x0_, 0, canvas_w - 1);
    const int32_t sy0 = std::clamp(y0_, 0, canvas_h - 1);
    const int32_t sx1 = std::clamp(x0_ + size_ - 1, 0, canvas_w - 1);
    const int32_t sy1 = std::clamp(y0_ + size_ - 1, 0, canvas_h - 1);
    const SmudgeTileView view = SmudgeTileView::Resolve(grid, sx0, sy0, sx1, sy1);

    const float k = ready_ ? static_cast<float>(std::clamp(keep, 0.0, 1.0)) : 0.0f;
    const float s = 1.0f - k;
    if (grid_.step > 1) {
        UpdateCoarse(view, canvas_w, canvas_h, k, s);
        ready_ = true;
        return;
    }
    const int32_t size = size_;
    const int32_t x0 = x0_;
    const int32_t y0 = y0_;

#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) num_threads(UpdateThreadCount()) \
        if(size >= kParallelUpdateMinSize)
#endif
    for (int32_t j = 0; j < size; ++j) {
        const int32_t py = std::clamp(y0 + j, 0, canvas_h - 1);
        const int32_t ty = FloorDivTile(py);
        const int32_t ly = py - ty * Tile::SIZE;
        const int32_t cy = ty - view.min_ty;
        const size_t tile_row_base = static_cast<size_t>(ly) * Tile::SIZE;
        const Color32* const* view_row = view.data.data() + static_cast<size_t>(cy) * view.cols;
        SmudgeInk* row = cells_.data() + static_cast<size_t>(j) * size;

        int32_t i = 0;
        while (i < size && x0 + i < 0) {
            const SmudgeInk under = Premultiply(view.At(0, py));
            SmudgeInk& acc = row[i];
            acc.r = acc.r * k + under.r * s;
            acc.g = acc.g * k + under.g * s;
            acc.b = acc.b * k + under.b * s;
            acc.a = acc.a * k + under.a * s;
            ++i;
        }

        const int32_t mid_end = std::min(size, canvas_w - x0);
        while (i < mid_end) {
            const int32_t px = x0 + i;
            const int32_t tx = px >> Tile::COORD_SHIFT;
            const int32_t lx_start = px & Tile::COORD_MASK;
            const int32_t span = std::min(mid_end - i, Tile::SIZE - lx_start);
            const Color32* tile_data = view_row[tx - view.min_tx];
            if (tile_data) {
                const Color32* src = tile_data + tile_row_base + lx_start;
                for (int32_t dx = 0; dx < span; ++dx) {
                    const SmudgeInk under = Premultiply(src[dx]);
                    SmudgeInk& acc = row[i + dx];
                    acc.r = acc.r * k + under.r * s;
                    acc.g = acc.g * k + under.g * s;
                    acc.b = acc.b * k + under.b * s;
                    acc.a = acc.a * k + under.a * s;
                }
            } else {
                for (int32_t dx = 0; dx < span; ++dx) {
                    SmudgeInk& acc = row[i + dx];
                    acc.r *= k;
                    acc.g *= k;
                    acc.b *= k;
                    acc.a *= k;
                }
            }
            i += span;
        }

        while (i < size) {
            const SmudgeInk under = Premultiply(view.At(canvas_w - 1, py));
            SmudgeInk& acc = row[i];
            acc.r = acc.r * k + under.r * s;
            acc.g = acc.g * k + under.g * s;
            acc.b = acc.b * k + under.b * s;
            acc.a = acc.a * k + under.a * s;
            ++i;
        }
    }
    ready_ = true;
}

bool SmudgeAccumulator::HasInk() const noexcept {
    if (!ready_) {
        return false;
    }
    return std::any_of(cells_.begin(), cells_.end(), [](const SmudgeInk& cell) { return cell.a > 0; });
}

void SmudgeAccumulator::Release() noexcept {
    ready_ = false;
    cells_.clear();
    cells_.shrink_to_fit();
}

// Patch acima de kSmudgePatchMaxCells: cada célula absorve a média do seu bloco step×step.
void SmudgeAccumulator::UpdateCoarse(const SmudgeTileView& view, int32_t canvas_w, int32_t canvas_h,
                                     float k, float s) {
    const int32_t step = grid_.step;
    const int32_t n = grid_.cells;
    const float area = static_cast<float>(step * step);
    const SmudgeOutsideCells outside = SmudgeOutsideCells::Columns(x0_, step, n, canvas_w);
#if defined(_OPENMP)
    #pragma omp parallel num_threads(UpdateThreadCount())
#endif
    {
    std::vector<Color32> pixels(static_cast<size_t>(size_));
    std::vector<SmudgeInk> sums(static_cast<size_t>(n));
    int summed_edge = 0;   // `sums` guarda a linha de células acima (1) ou abaixo (2) da folha
    // Dinâmico: as linhas de dentro da folha, que são as caras, ficam juntas no meio do patch; em
    // fatias fixas elas cairiam todas nas mesmas poucas threads.
#if defined(_OPENMP)
    #pragma omp for schedule(dynamic, kSmudgeCoarseRowChunk)
#endif
    for (int32_t cj = 0; cj < n; ++cj) {
        const int edge = SmudgeOutsideCells::RowEdge(y0_, step, cj, canvas_h);
        const bool same_as_previous = (edge != 0 && edge == summed_edge);
        summed_edge = edge;
        for (int32_t r = 0; r < step && !same_as_previous; ++r) {
            if (r == 0) {
                std::fill(sums.begin(), sums.end(), SmudgeInk{});
            }
            const int32_t py = std::clamp(y0_ + cj * step + r, 0, canvas_h - 1);
            view.CopyClampedRow(py, x0_, size_, canvas_w, pixels.data());
            for (int32_t ci = 0; ci < n; ci = outside.Next(ci, n)) {
                SmudgeInk& sum = sums[static_cast<size_t>(ci)];
                const Color32* block = pixels.data() + static_cast<size_t>(ci) * step;
                for (int32_t c = 0; c < step; ++c) {
                    const SmudgeInk under = Premultiply(block[c]);
                    sum.r += under.r;
                    sum.g += under.g;
                    sum.b += under.b;
                    sum.a += under.a;
                }
            }
        }
        if (!same_as_previous) {
            outside.Spread(sums.data(), n);
        }
        SmudgeInk* row = cells_.data() + static_cast<size_t>(cj) * n;
        for (int32_t ci = 0; ci < n; ++ci) {
            const SmudgeInk& sum = sums[static_cast<size_t>(ci)];
            SmudgeInk& acc = row[ci];
            acc.r = acc.r * k + (sum.r / area) * s;
            acc.g = acc.g * k + (sum.g / area) * s;
            acc.b = acc.b * k + (sum.b / area) * s;
            acc.a = acc.a * k + (sum.a / area) * s;
        }
    }
    }
}

const SmudgeInk* SmudgeAccumulator::Find(int32_t x, int32_t y) const noexcept {
    const int32_t i = x - x0_;
    const int32_t j = y - y0_;
    if (!ready_ || i < 0 || j < 0 || i >= size_ || j >= size_) {
        return nullptr;
    }
    const size_t cell_row = static_cast<size_t>(j / grid_.step);
    const size_t cell_col = static_cast<size_t>(i / grid_.step);
    return &cells_[cell_row * static_cast<size_t>(grid_.cells) + cell_col];
}

SmudgeInk SmudgeAccumulator::SampleWithRow(int32_t x, const BilinearRow& row) const noexcept {
    const BilinearTap tap = BilinearTap::ColAt(x - x0_, row, grid_.step, grid_.cells);
    const SmudgeInk& c00 = cells_[tap.i00];
    const SmudgeInk& c01 = cells_[tap.i01];
    const SmudgeInk& c10 = cells_[tap.i10];
    const SmudgeInk& c11 = cells_[tap.i11];
    SmudgeInk out;
    out.r = Bilerp(tap, c00.r, c01.r, c10.r, c11.r);
    out.g = Bilerp(tap, c00.g, c01.g, c10.g, c11.g);
    out.b = Bilerp(tap, c00.b, c01.b, c10.b, c11.b);
    out.a = Bilerp(tap, c00.a, c01.a, c10.a, c11.a);
    return out;
}

SmudgeInk SmudgeAccumulator::Sample(int32_t x, int32_t y) const noexcept {
    return SampleWithRow(x, SampleRow(y));
}

} // namespace Draw
