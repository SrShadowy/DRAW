#include "../src/render/blend_row_normal.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

// Opacidades de camada que a conta precisa cobrir: a cheia (atalhos de cópia), o meio, valores perto
// dos dois extremos e o passo de 1/255. As duas últimas ficam fora do uso normal e garantem que a
// função vale para qualquer entrada: uma tão pequena que a cobertura vira número subnormal, e uma
// acima de 1.
const float kOpacities[] = {1.0f, 0.6f, 0.5f, 0.999f, 0.01f, 1.0f / 255.0f, 1e-40f, 1.5f};

// Alfas onde a conta troca de caminho (vazio, opaco) e os vizinhos deles.
const uint8_t kEdgeAlphas[] = {0, 1, 2, 127, 128, 254, 255};

struct Lcg {
    uint32_t state;
    uint32_t Next() noexcept {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    }
    uint8_t Byte() noexcept { return static_cast<uint8_t>(Next()); }
};

bool SameBytes(const std::vector<Color32>& a, const std::vector<Color32>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(Color32)) == 0;
}

// Mescla `src` sobre uma cópia de `dst` com as duas versões e exige o mesmo resultado, byte a byte.
void ExpectSameRow(const std::vector<Color32>& dst, const std::vector<Color32>& src, float opacity) {
    std::vector<Color32> expected = dst;
    std::vector<Color32> actual = dst;
    BlendNormalRowReference(expected.data(), src.data(), src.size(), opacity);
    BlendNormalRow(actual.data(), src.data(), src.size(), opacity);
    assert(SameBytes(expected, actual));
    (void)expected;
    (void)actual;
}

// Teste 1: todo par (alfa de origem, alfa de destino), com cores variadas, em todas as opacidades.
void TestEveryAlphaPair() {
    constexpr size_t kPixelsPerPair = 8;
    constexpr int kAlphaLevels = 256;
    std::vector<Color32> src(static_cast<size_t>(kAlphaLevels) * kPixelsPerPair);
    std::vector<Color32> dst(src.size());
    Lcg rng{2024u};
    for (int src_alpha = 0; src_alpha < kAlphaLevels; ++src_alpha) {
        for (int dst_alpha = 0; dst_alpha < kAlphaLevels; ++dst_alpha) {
            for (size_t k = 0; k < kPixelsPerPair; ++k) {
                const size_t i = static_cast<size_t>(dst_alpha) * kPixelsPerPair + k;
                src[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(src_alpha));
                dst[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(dst_alpha));
            }
        }
        // Cores nos extremos, onde o arredondamento e o corte em 0..255 aparecem.
        src[0] = Color32(0, 255, 0, static_cast<uint8_t>(src_alpha));
        dst[0] = Color32(255, 0, 255, 0);
        src[kPixelsPerPair] = Color32(255, 0, 255, static_cast<uint8_t>(src_alpha));
        dst[kPixelsPerPair] = Color32(0, 255, 0, 1);
        for (float opacity : kOpacities) {
            ExpectSameRow(dst, src, opacity);
        }
    }
    std::cout << "Teste 1: todo par de alfas, em todas as opacidades — igual à referência. OK" << std::endl;
}

// Teste 2: alfas misturados dentro do mesmo grupo de 4 pixels (vazio, opaco e meio-termo lado a lado).
void TestMixedAlphasInOneStep() {
    constexpr size_t kPixels = 1 << 16;
    constexpr uint32_t kEdgeChancePercent = 70;
    constexpr uint32_t kPercent = 100;
    std::vector<Color32> src(kPixels);
    std::vector<Color32> dst(kPixels);
    Lcg rng{77u};
    const size_t edge_count = sizeof(kEdgeAlphas) / sizeof(kEdgeAlphas[0]);
    const auto alpha = [&rng, edge_count]() {
        if (rng.Next() % kPercent < kEdgeChancePercent) {
            return kEdgeAlphas[rng.Next() % edge_count];
        }
        return rng.Byte();
    };
    for (size_t i = 0; i < kPixels; ++i) {
        src[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), alpha());
        dst[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), alpha());
    }
    for (float opacity : kOpacities) {
        ExpectSameRow(dst, src, opacity);
    }
    std::cout << "Teste 2: alfas misturados no mesmo grupo de 4 pixels. OK" << std::endl;
}

// Teste 3: qualquer comprimento e qualquer começo — a sobra do grupo de 4 sai igual e nada fora do
// trecho é tocado.
void TestAnyLengthAndOffset() {
    constexpr size_t kMaxCount = 21;
    constexpr size_t kMaxOffset = 4;
    constexpr size_t kGuard = 8;
    const Color32 guard_color(9, 8, 7, 6);
    Lcg rng{5u};
    for (size_t offset = 0; offset < kMaxOffset; ++offset) {
        for (size_t count = 0; count <= kMaxCount; ++count) {
            const size_t total = offset + count + kGuard;
            std::vector<Color32> src(total);
            std::vector<Color32> dst(total, guard_color);
            for (size_t i = 0; i < total; ++i) {
                src[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), rng.Byte());
            }
            for (size_t i = offset; i < offset + count; ++i) {
                dst[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), rng.Byte());
            }
            for (float opacity : kOpacities) {
                std::vector<Color32> expected = dst;
                std::vector<Color32> actual = dst;
                BlendNormalRowReference(expected.data() + offset, src.data() + offset, count, opacity);
                BlendNormalRow(actual.data() + offset, src.data() + offset, count, opacity);
                assert(SameBytes(expected, actual));
                for (size_t i = 0; i < total; ++i) {
                    const bool outside = (i < offset || i >= offset + count);
                    assert(!outside || actual[i] == guard_color);
                    (void)outside;
                }
            }
        }
    }
    std::cout << "Teste 3: qualquer comprimento e começo; nada fora do trecho muda. OK" << std::endl;
}

// Teste 4: opacidade zero não muda nada, nas duas versões.
void TestZeroOpacityChangesNothing() {
    constexpr size_t kPixels = 4096;
    std::vector<Color32> src(kPixels);
    std::vector<Color32> dst(kPixels);
    Lcg rng{31u};
    for (size_t i = 0; i < kPixels; ++i) {
        src[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), rng.Byte());
        dst[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), rng.Byte());
    }
    std::vector<Color32> by_row = dst;
    BlendNormalRow(by_row.data(), src.data(), kPixels, 0.0f);
    assert(SameBytes(by_row, dst));
    std::vector<Color32> by_reference = dst;
    BlendNormalRowReference(by_reference.data(), src.data(), kPixels, 0.0f);
    assert(SameBytes(by_reference, dst));
    std::cout << "Teste 4: opacidade zero não muda nada. OK" << std::endl;
}

} // namespace

int main(int, char**) {
    TestEveryAlphaPair();
    TestMixedAlphasInOneStep();
    TestAnyLengthAndOffset();
    TestZeroOpacityChangesNothing();
    std::cout << "BlendRowNormal: todos os testes passaram." << std::endl;
    return 0;
}
