// A mistura por pixel do modo Cor em SSE2 (BlendColorPixel) tem de dar os mesmos bytes da conta de
// referência, um canal por vez (BlendColorPixelReference), em qualquer destino, tinta, alfa e dither.
#include "../src/brush/brush_tile_stamper_color_blend.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <random>

using namespace Draw;

namespace {

constexpr uint32_t kSeed = 20261213u;
constexpr int kRandomCases = 3000000;
constexpr int kChannelLevels = 256;
constexpr int kChoiceCount = 4;        // sorteio de 0 a 3 para escolher o tipo do caso
constexpr double kTinyAlpha = 1e-6;    // abaixo do mínimo de composição sobre destino quase vazio
constexpr int kSweepInkStep = 51;      // 0, 51, …, 255
constexpr int kSweepAlphaSteps = 16;

struct Mismatch {
    int count = 0;
};

void Compare(const DabContext& ctx, Color32 dst, double src_a, double dither_u, Mismatch& mismatch) {
    Color32 expected = dst;
    Color32 actual = dst;
    const bool expected_changed = BlendColorPixelReference(ctx, expected, src_a, dither_u);
    const bool actual_changed = BlendColorPixelAsCompiled(ctx, actual, src_a, dither_u);
    if (expected == actual && expected_changed == actual_changed) return;

    if (mismatch.count == 0) {
        std::cerr << "ColorBlendPixel: diferença com dst=(" << int(dst.r) << "," << int(dst.g) << ","
                  << int(dst.b) << "," << int(dst.a) << ") tinta=(" << ctx.ink_r << "," << ctx.ink_g
                  << "," << ctx.ink_b << ") src_a=" << src_a << " dither=" << dither_u
                  << " trava=" << ctx.lock_alpha << ": referência=(" << int(expected.r) << ","
                  << int(expected.g) << "," << int(expected.b) << "," << int(expected.a)
                  << ") sse2=(" << int(actual.r) << "," << int(actual.g) << "," << int(actual.b)
                  << "," << int(actual.a) << ")\n";
    }
    ++mismatch.count;
}

// Casos sorteados: destinos vazios, opacos e quaisquer; tinta inteira e fracionária; alfa do carimbo
// de quase zero a um; dither do próprio motor.
void RandomCases(Mismatch& mismatch) {
    std::mt19937 rng(kSeed);
    std::uniform_int_distribution<int> channel(0, kChannelLevels - 1);
    std::uniform_int_distribution<int> choice(0, kChoiceCount - 1);
    std::uniform_real_distribution<double> unit(0, 1);
    std::uniform_int_distribution<int32_t> coord(-100000, 100000);
    std::uniform_int_distribution<uint32_t> dab(0, 5000);

    for (int i = 0; i < kRandomCases; ++i) {
        DabContext ctx;
        const bool integer_ink = (choice(rng) == 0);
        ctx.ink_r = integer_ink ? channel(rng) : unit(rng) * kChannelMax;
        ctx.ink_g = integer_ink ? channel(rng) : unit(rng) * kChannelMax;
        ctx.ink_b = integer_ink ? channel(rng) : unit(rng) * kChannelMax;
        ctx.lock_alpha = (choice(rng) == 0);

        Color32 dst(static_cast<uint8_t>(channel(rng)), static_cast<uint8_t>(channel(rng)),
                    static_cast<uint8_t>(channel(rng)), static_cast<uint8_t>(channel(rng)));
        const int alpha_kind = choice(rng);
        if (alpha_kind == 0) dst.a = 0;
        if (alpha_kind == 1) dst.a = 255;

        double src_a = unit(rng);
        const int src_kind = choice(rng);
        if (src_kind == 0) src_a = kOpaqueUnit;
        if (src_kind == 1) src_a *= kMinSignificantAlpha;

        const double dither_u = DabDitherUnit(coord(rng), coord(rng), dab(rng));
        Compare(ctx, dst, src_a, dither_u, mismatch);
    }
}

// Varredura regular: todo alfa de destino contra tintas inteiras (onde o resultado cai em inteiro
// exato e o dither não pode entrar) e a borda do mínimo de composição.
void SweepCases(Mismatch& mismatch) {
    for (int lock = 0; lock < 2; ++lock) {
        for (int ink = 0; ink < kChannelLevels; ink += kSweepInkStep) {
            DabContext ctx;
            ctx.ink_r = ink;
            ctx.ink_g = kChannelLevels - 1 - ink;
            ctx.ink_b = ink;
            ctx.lock_alpha = (lock == 1);
            for (int alpha = 0; alpha < kChannelLevels; ++alpha) {
                for (int step = 0; step <= kSweepAlphaSteps; ++step) {
                    const double src_a = (step == 0) ? kTinyAlpha : static_cast<double>(step) / kSweepAlphaSteps;
                    const Color32 dst(static_cast<uint8_t>(ink), static_cast<uint8_t>(alpha),
                                      static_cast<uint8_t>(kChannelLevels - 1 - alpha),
                                      static_cast<uint8_t>(alpha));
                    Compare(ctx, dst, src_a, DabDitherUnit(alpha, step, static_cast<uint32_t>(ink)), mismatch);
                }
            }
        }
    }
}

} // namespace

int main(int, char**) {
    Mismatch mismatch;
    RandomCases(mismatch);
    SweepCases(mismatch);
    if (mismatch.count != 0) {
        std::cerr << "ColorBlendPixel: " << mismatch.count << " casos diferentes\n";
        return 1;
    }
    std::cout << "OK\n";
    return 0;
}
