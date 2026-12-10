#include "smudge_mix.hpp"
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include <array>

// SmudgeMixPatch: mistura das cores carregadas dentro da largura da ponta (BrushParams::smudge_tip_mix).
// Separado de smudge_mix.cpp (teto G5).

namespace Draw {

namespace {

// Abaixo disto a ponta não carrega tinta que dê uma cor média.
constexpr double kMinTipInk = 1e-6;

// Tinta somada de um trecho do patch, em precisão dupla (somas de até 2048² células).
struct TipInkSum {
    std::array<double, kMixBands> c{};
    double a = 0;
};

} // namespace

void SmudgeMixPatch::MixAcrossTip(Vec2 center, double radius, double amount) {
    if (!ready_ || amount <= 0 || cells_.empty()) {
        return;
    }
    const int32_t n = grid_.cells;
    const double step = grid_.step;
    const double radius2 = radius * radius;
    const int threads = MixStampThreads(static_cast<int64_t>(n) * n);

    // Cor média do que a ponta carrega: só as células dentro do círculo do carimbo. O patch é um
    // quadrado maior que a ponta, e os cantos guardam tela que o carimbo nunca toca.
    std::vector<TipInkSum> row_sums(static_cast<size_t>(n));
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) num_threads(threads) if(threads > 1)
#endif
    for (int32_t j = 0; j < n; ++j) {
        const double dy = y0_ + (j + kHalfUnit) * step - center.y;
        const double dy2 = dy * dy;
        if (dy2 > radius2) {
            continue;
        }
        TipInkSum sum;
        const MixInk* row = cells_.data() + static_cast<size_t>(j) * n;
        for (int32_t i = 0; i < n; ++i) {
            const double dx = x0_ + (i + kHalfUnit) * step - center.x;
            if (dx * dx + dy2 > radius2) {
                continue;
            }
            sum.a += row[i].a;
            for (int b = 0; b < kMixBands; ++b) {
                sum.c[b] += row[i].c[b];
            }
        }
        row_sums[static_cast<size_t>(j)] = sum;
    }

    // As linhas entram na soma sempre na mesma ordem: o total não depende de quantas threads somaram
    // (o traço tem de sair igual em qualquer máquina, I8).
    TipInkSum total;
    for (const TipInkSum& sum : row_sums) {
        total.a += sum.a;
        for (int b = 0; b < kMixBands; ++b) {
            total.c[b] += sum.c[b];
        }
    }
    if (total.a <= kMinTipInk) {
        return;
    }
    MixVector mean{};
    for (int b = 0; b < kMixBands; ++b) {
        mean[b] = static_cast<float>(total.c[b] / total.a);
    }

    // Cada célula puxa a COR para a média e mantém a própria QUANTIDADE de tinta (c = a · cor).
    const float pull = static_cast<float>(amount);
#if defined(_OPENMP)
    #pragma omp parallel for schedule(static) num_threads(threads) if(threads > 1)
#endif
    for (int32_t j = 0; j < n; ++j) {
        MixInk* row = cells_.data() + static_cast<size_t>(j) * n;
        for (int32_t i = 0; i < n; ++i) {
            MixInk& cell = row[i];
            for (int b = 0; b < kMixBands; ++b) {
                cell.c[b] += (mean[b] * cell.a - cell.c[b]) * pull;
            }
        }
    }
}

} // namespace Draw
