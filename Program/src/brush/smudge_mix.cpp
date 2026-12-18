#include "smudge_mix.hpp"
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include <algorithm>
#include <cmath>
#include <thread>
#if defined(_OPENMP)
#include <omp.h>
#endif

namespace Draw {

namespace {

// Lado do patch (px) a partir do qual a absorção divide as linhas entre threads, e área (px) do carimbo
// a partir da qual as faixas de linhas são repartidas (StampMixBatch). Medido em 2026-12-09 no Óleo Real
// (mix_bench, ms por 1000 px de traço, mesmo resultado bit a bit): com 384 px / 160² o óleo de 48 px
// levava 101 ms, o de 100 px 245 ms e o de 200 px 340 ms, tudo serial; com 64 px / 64², 27, 52 e 96 ms.
// Abaixo de 64 px o patch é pequeno demais para pagar a sincronização.
constexpr int32_t kParallelMixMinSize = 64;
// Teto de threads do OpenMP da mistura. Histórico: com uma região paralela POR TILE, 12 threads perdiam
// para 6 no Óleo Real 400 px (p50 12,4–16,0 ms contra 8,1–8,4 ms; o dedo com 24 threads já era 4× mais
// lento — ver done.md). Com uma região só por carimbo (StampMixBatch), medido em 2026-12-09 (--bench
// oil_real_large, 30 eventos, 2 execuções): 6 threads p50 4,8–5,0 ms, 12 threads p50 3,2–3,3 ms, 16
// threads p50 3,1–3,4 ms. Trabalho pequeno (abaixo de kMixSmallWorkPixels) fica com 6: no óleo de 48 px
// 12 threads foi pior (mix_bench 32,6 contra 29,2 ms por 1000 px).
constexpr int kMaxMixThreads = 12;
constexpr int kSmallMixThreads = 6;
constexpr int64_t kMixSmallWorkPixels = 128 * 128;
constexpr int64_t kParallelMixStampMinPixels = 64 * 64;

// Threads para `pixels` de trabalho, limitadas pelo hardware. Conta todas as threads da máquina: quem
// chama (a thread da interface) é uma das que trabalham e fica presa até o carimbo acabar, então
// reservar um núcleo para ela só deixava esse núcleo parado (com 2 threads, metade da máquina).
[[nodiscard]] int MixThreadCount(int64_t pixels) noexcept {
    static const int usable = []() {
        const unsigned int hardware = std::thread::hardware_concurrency();
        return (hardware > 1) ? static_cast<int>(hardware) : 1;
    }();
    const int cap = (pixels < kMixSmallWorkPixels) ? kSmallMixThreads : kMaxMixThreads;
    return std::min(usable, cap);
}

} // namespace

// Tinta própria reposta no patch a cada carimbo; amount 0 = nenhuma.
struct MixPaintLoad {
    MixVector value{};
    float alpha{};
    float amount{};
    bool active = false;
};

namespace {

void LoadCell(MixInk& cell, const MixPaintLoad& load) noexcept {
    cell.a += (load.alpha - cell.a) * load.amount;
    for (int b = 0; b < kMixBands; ++b) {
        cell.c[b] += (load.value[b] * load.alpha - cell.c[b]) * load.amount;
    }
}

// Codificação de `under` pela entrada do cache; recodifica (e guarda) só se a cor mudou.
const MixVector& CachedEncode(EncodedUnder& entry, Color32 under, EncodeMemo& memo) noexcept {
    if (entry.color != under) {
        entry.color = under;
        entry.value = memo.Get(under);
    }
    return entry.value;
}

} // namespace

int MixStampThreads(int64_t pixels) noexcept {
    if (pixels < kParallelMixStampMinPixels) {
        return 1;
    }
#if defined(_OPENMP)
    if (omp_in_parallel()) {
        return 1;
    }
#endif
    return MixThreadCount(pixels);
}

void SmudgeMixPatch::Update(const SparseGrid& grid, Vec2 center, int32_t extent,
                            int32_t canvas_w, int32_t canvas_h, double keep, ColorMixMode mode,
                            Color32 load_color, double load_amount, const WetPickup& wet) {
    // Canvas sem área: nada é absorvido e o patch só recebe carga se já existia.
    const bool was_ready = ready_;
    if (!ready_) {
        grid_ = SmudgePatchGrid::ForExtent(extent);
        size_ = grid_.PixelSide();
        mode_ = mode;
        const size_t cells = static_cast<size_t>(grid_.cells) * grid_.cells;
        cells_.assign(cells, MixInk{});
        // O cache é por pixel: só vale com célula = pixel.
        if (grid_.step == 1 && cells <= kMaxEncodedCacheCells) {
            encoded_.assign(cells, EncodedUnder{});
        } else {
            encoded_.clear();
            encoded_.shrink_to_fit();
        }
    }
    x0_ = static_cast<int32_t>(std::floor(center.x)) - size_ / 2;
    y0_ = static_cast<int32_t>(std::floor(center.y)) - size_ / 2;

    MixPaintLoad load;
    load.amount = static_cast<float>(std::clamp(load_amount, 0.0, 1.0));
    load.active = (load.amount > 0.0f);
    if (load.active) {
        load.alpha = static_cast<float>(load_color.a * kInvChannelMax);
        load.value = EncodeMix(mode_, load_color);
    }
    if (canvas_w <= 0 || canvas_h <= 0) {
        if (was_ready && load.active) {
            for (MixInk& cell : cells_) {
                LoadCell(cell, load);
            }
        }
        return;
    }
    const SmudgeTileView view = SmudgeTileView::Resolve(
        grid,
        std::clamp(x0_, 0, canvas_w - 1), std::clamp(y0_, 0, canvas_h - 1),
        std::clamp(x0_ + size_ - 1, 0, canvas_w - 1), std::clamp(y0_ + size_ - 1, 0, canvas_h - 1));
    SmudgeTileView wet_view;
    if (wet.Active()) {
        wet_view = SmudgeTileView::Resolve(
            *wet.grid,
            std::clamp(x0_, 0, canvas_w - 1), std::clamp(y0_, 0, canvas_h - 1),
            std::clamp(x0_ + size_ - 1, 0, canvas_w - 1), std::clamp(y0_ + size_ - 1, 0, canvas_h - 1));
    }

    const float k = ready_ ? static_cast<float>(std::clamp(keep, 0.0, 1.0)) : 0.0f;
    if (grid_.step > 1) {
        UpdateCoarse(view, wet.Active() ? &wet_view : nullptr, wet, canvas_w, canvas_h, k, load);
        ready_ = true;
        return;
    }
#if defined(_OPENMP)
    #pragma omp parallel num_threads(MixThreadCount(int64_t{size_} * size_)) if(size_ >= kParallelMixMinSize)
#endif
    {
    EncodeMemo& memo = ThreadEncodeMemo(mode_);
    static thread_local std::vector<Color32> under_row;
    static thread_local std::vector<Color32> wet_row;
    if (under_row.size() < static_cast<size_t>(size_)) {
        under_row.resize(static_cast<size_t>(size_));
    }
    if (wet.Active() && wet_row.size() < static_cast<size_t>(size_)) {
        wet_row.resize(static_cast<size_t>(size_));
    }
#if defined(_OPENMP)
    #pragma omp for schedule(static)
#endif
    for (int32_t j = 0; j < size_; ++j) {
        const int32_t py = std::clamp(y0_ + j, 0, canvas_h - 1);
        view.CopyClampedRow(py, x0_, size_, canvas_w, under_row.data());
        if (wet.Active()) {
            wet_view.CopyClampedRow(py, x0_, size_, canvas_w, wet_row.data());
        }
        MixInk* row = cells_.data() + static_cast<size_t>(j) * size_;
        EncodedUnder* cache_row = encoded_.empty()
            ? nullptr
            : encoded_.data() + static_cast<size_t>(WrapCoord(y0_ + j)) * size_;
        int32_t cache_col = WrapCoord(x0_);
        for (int32_t i = 0; i < size_; ++i) {
            const int32_t slot = cache_col;
            cache_col = (cache_col + 1 == size_) ? 0 : cache_col + 1;
            const Color32 under = under_row[i];
            MixInk& acc = row[i];
            float weight = static_cast<float>(under.a * kInvChannelMax) * (1.0f - k);
            if (wet.Active()) {
                weight *= static_cast<float>(wet.FactorFor(wet_row[i]));
            }
            acc.a = acc.a * k + weight;
            if (weight <= 0.0f) {
                for (float& c : acc.c) {
                    c *= k;
                }
            } else {
                const MixVector& value =
                    cache_row ? CachedEncode(cache_row[slot], under, memo) : memo.Get(under);
                for (int b = 0; b < kMixBands; ++b) {
                    acc.c[b] = acc.c[b] * k + value[b] * weight;
                }
            }
            if (load.active) {
                LoadCell(acc, load);
            }
        }
    }
    }
    ready_ = true;
}

// Patch acima de kSmudgePatchMaxCells: cada célula absorve a média do seu bloco step×step, em alfa e em
// cor codificada ponderada pelo alfa (a mesma média que a célula acumula), e depois recebe a carga.
void SmudgeMixPatch::UpdateCoarse(const SmudgeTileView& view, const SmudgeTileView* wet_view,
                                  const WetPickup& wet, int32_t canvas_w, int32_t canvas_h, float k,
                                  const MixPaintLoad& load) {
    const int32_t step = grid_.step;
    const int32_t n = grid_.cells;
    const float area = static_cast<float>(step * step);
    const float fresh = 1 - k;
    const SmudgeOutsideCells outside = SmudgeOutsideCells::Columns(x0_, step, n, canvas_w);
#if defined(_OPENMP)
    #pragma omp parallel num_threads(MixThreadCount(int64_t{size_} * size_))
#endif
    {
    EncodeMemo& memo = ThreadEncodeMemo(mode_);
    static thread_local std::vector<Color32> pixels;
    static thread_local std::vector<Color32> wet_pixels;
    static thread_local std::vector<MixInk> sums;
    if (pixels.size() < static_cast<size_t>(size_)) {
        pixels.resize(static_cast<size_t>(size_));
    }
    if (wet_view && wet_pixels.size() < static_cast<size_t>(size_)) {
        wet_pixels.resize(static_cast<size_t>(size_));
    }
    if (sums.size() < static_cast<size_t>(n)) {
        sums.resize(static_cast<size_t>(n));
    }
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
                std::fill_n(sums.data(), static_cast<size_t>(n), MixInk{});
            }
            const int32_t py = std::clamp(y0_ + cj * step + r, 0, canvas_h - 1);
            view.CopyClampedRow(py, x0_, size_, canvas_w, pixels.data());
            if (wet_view) {
                wet_view->CopyClampedRow(py, x0_, size_, canvas_w, wet_pixels.data());
            }
            for (int32_t ci = 0; ci < n; ci = outside.Next(ci, n)) {
                MixInk& sum = sums[static_cast<size_t>(ci)];
                const Color32* block = pixels.data() + static_cast<size_t>(ci) * step;
                for (int32_t c = 0; c < step; ++c) {
                    const Color32 under = block[c];
                    if (under.a == 0) {
                        continue;
                    }
                    float alpha = static_cast<float>(under.a * kInvChannelMax);
                    if (wet_view) {
                        const size_t at = static_cast<size_t>(ci) * step + c;
                        alpha *= static_cast<float>(wet.FactorFor(wet_pixels[at]));
                    }
                    const MixVector& value = memo.Get(under);
                    sum.a += alpha;
                    for (int b = 0; b < kMixBands; ++b) {
                        sum.c[b] += value[b] * alpha;
                    }
                }
            }
        }
        if (!same_as_previous) {
            outside.Spread(sums.data(), n);
        }
        MixInk* row = cells_.data() + static_cast<size_t>(cj) * n;
        for (int32_t ci = 0; ci < n; ++ci) {
            const MixInk& sum = sums[static_cast<size_t>(ci)];
            MixInk& acc = row[ci];
            acc.a = acc.a * k + (sum.a / area) * fresh;
            for (int b = 0; b < kMixBands; ++b) {
                acc.c[b] = acc.c[b] * k + (sum.c[b] / area) * fresh;
            }
            if (load.active) {
                LoadCell(acc, load);
            }
        }
    }
    }
}

MixInk SmudgeMixPatch::SampleWithRow(int32_t x, const BilinearRow& row) const noexcept {
    const BilinearTap tap = BilinearTap::ColAt(x - x0_, row, grid_.step, grid_.cells);
    const MixInk& c00 = cells_[tap.i00];
    const MixInk& c01 = cells_[tap.i01];
    const MixInk& c10 = cells_[tap.i10];
    const MixInk& c11 = cells_[tap.i11];
    MixInk out;
    out.a = Bilerp(tap, c00.a, c01.a, c10.a, c11.a);
    for (int b = 0; b < kMixBands; ++b) {
        out.c[b] = Bilerp(tap, c00.c[b], c01.c[b], c10.c[b], c11.c[b]);
    }
    return out;
}

MixInk SmudgeMixPatch::Sample(int32_t x, int32_t y) const noexcept {
    return SampleWithRow(x, SampleRow(y));
}

void SmudgeMixPatch::Release() noexcept {
    ready_ = false;
    cells_.clear();
    cells_.shrink_to_fit();
    encoded_.clear();
    encoded_.shrink_to_fit();
}

} // namespace Draw
