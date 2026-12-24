#include "../src/render/blend_row.hpp"
#include "../src/render/blend_row_separable.hpp"
#include "../src/render/blend_row_source.hpp"
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <iterator>
#include <vector>

using namespace Draw;

namespace {

const BlendMode kAllModes[] = {
    BlendMode::Normal,     BlendMode::Multiply,  BlendMode::Screen,     BlendMode::Overlay,
    BlendMode::Luminosity, BlendMode::Shade,     BlendMode::Color,      BlendMode::BinaryThreshold,
    BlendMode::Darken,     BlendMode::Lighten,   BlendMode::ColorDodge, BlendMode::ColorBurn,
    BlendMode::HardLight,  BlendMode::SoftLight, BlendMode::Difference, BlendMode::LinearLight, BlendMode::Hue,
    BlendMode::Saturation, BlendMode::Luminance, BlendMode::DarkerColor, BlendMode::LighterColor,
    BlendMode::Exclusion,  BlendMode::VividLight, BlendMode::PinLight,  BlendMode::HardMix,
    BlendMode::Subtract,   BlendMode::Divide,    BlendMode::Dissolve};
static_assert(std::size(kAllModes) == static_cast<size_t>(kLastBlendMode) + 1);

// Os modos que têm de ter a versão de 4 pixels por vez num build com SSE2: todos menos o Normal
// e o Dissolver.
const BlendMode kFastModes[] = {
    BlendMode::Multiply,  BlendMode::Screen,  BlendMode::Overlay, BlendMode::HardLight,
    BlendMode::SoftLight, BlendMode::Luminosity, BlendMode::Shade, BlendMode::Darken,
    BlendMode::Lighten,   BlendMode::Difference, BlendMode::ColorDodge, BlendMode::ColorBurn,
    BlendMode::Color,     BlendMode::BinaryThreshold, BlendMode::LinearLight, BlendMode::Hue,
    BlendMode::Saturation, BlendMode::Luminance, BlendMode::DarkerColor, BlendMode::LighterColor,
    BlendMode::Exclusion, BlendMode::VividLight, BlendMode::PinLight, BlendMode::HardMix,
    BlendMode::Subtract,  BlendMode::Divide};

// Opacidades de camada: a cheia, o meio, perto dos extremos, o passo de 1/255, uma subnormal e uma
// acima de 1 (fora do uso normal: a função tem de valer para qualquer entrada).
const float kOpacities[] = {1.0f, 0.6f, 0.5f, 0.999f, 0.01f, 1.0f / 255.0f, 1e-40f, 1.5f};
const uint8_t kEdgeAlphas[] = {0, 1, 2, 127, 128, 254, 255};
constexpr int kLevels = 256;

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

uint8_t MixedAlpha(Lcg& rng) {
    constexpr uint32_t kEdgeChancePercent = 70;
    constexpr uint32_t kPercent = 100;
    if (rng.Next() % kPercent < kEdgeChancePercent) {
        return kEdgeAlphas[rng.Next() % (sizeof(kEdgeAlphas) / sizeof(kEdgeAlphas[0]))];
    }
    return rng.Byte();
}

void ExpectSameModeRow(BlendMode mode, const std::vector<Color32>& dst, const std::vector<Color32>& src,
                       float opacity) {
    std::vector<Color32> expected = dst;
    std::vector<Color32> actual = dst;
    BlendModeRowReference(mode, expected.data(), src.data(), src.size(), opacity);
    BlendModeRow(mode, actual.data(), src.data(), src.size(), opacity);
    assert(SameBytes(expected, actual));
    (void)expected;
    (void)actual;
}

// Teste 1: num build com SSE2, os modos usam mesmo a versão rápida.
void TestFastModesAreFast() {
#if defined(__SSE2__) || defined(_M_X64)
    for (BlendMode mode : kFastModes) {
        assert(HasFastModeRow(mode));
        (void)mode;
    }
#endif
    assert(!HasFastModeRow(BlendMode::Normal));   // o Normal tem a função própria (BlendNormalRow)
    std::cout << "Teste 1: os modos além do Normal têm a versão de 4 pixels por vez. OK" << std::endl;
}

// Teste 2: a conta de cada canal, em todo par (destino, origem) de 0 a 255. Com os dois opacos e
// opacidade 1 o resultado é a própria função de mistura do modo.
void TestEveryChannelPair() {
    std::vector<Color32> src(static_cast<size_t>(kLevels) * kLevels);
    std::vector<Color32> dst(src.size());
    for (int d = 0; d < kLevels; ++d) {
        for (int s = 0; s < kLevels; ++s) {
            const size_t i = static_cast<size_t>(d) * kLevels + static_cast<size_t>(s);
            // Três pares por pixel: (d, s), (s, d) e (255 - d, s).
            src[i] = Color32(static_cast<uint8_t>(s), static_cast<uint8_t>(d), static_cast<uint8_t>(s), 255);
            dst[i] = Color32(static_cast<uint8_t>(d), static_cast<uint8_t>(s), static_cast<uint8_t>(255 - d), 255);
        }
    }
    for (BlendMode mode : kAllModes) {
        ExpectSameModeRow(mode, dst, src, 1.0f);
        ExpectSameModeRow(mode, dst, src, 0.6f);
    }
    std::cout << "Teste 2: todo par de canais, em todos os modos — igual à referência. OK" << std::endl;
}

// Teste 3: todo par (alfa de origem, alfa de destino), com cores variadas, em todas as opacidades.
void TestEveryAlphaPair() {
    constexpr size_t kPixelsPerPair = 4;
    std::vector<Color32> src(static_cast<size_t>(kLevels) * kPixelsPerPair);
    std::vector<Color32> dst(src.size());
    Lcg rng{2025u};
    for (int src_alpha = 0; src_alpha < kLevels; ++src_alpha) {
        for (int dst_alpha = 0; dst_alpha < kLevels; ++dst_alpha) {
            for (size_t k = 0; k < kPixelsPerPair; ++k) {
                const size_t i = static_cast<size_t>(dst_alpha) * kPixelsPerPair + k;
                src[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(src_alpha));
                dst[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(dst_alpha));
            }
        }
        for (BlendMode mode : kFastModes) {
            for (float opacity : kOpacities) {
                ExpectSameModeRow(mode, dst, src, opacity);
            }
        }
    }
    std::cout << "Teste 3: todo par de alfas, em todas as opacidades, em todos os modos rápidos. OK" << std::endl;
}

// Teste 4: alfas misturados no mesmo grupo de 4; qualquer comprimento e começo, sem tocar fora.
void TestMixedGroupsAndTails() {
    constexpr size_t kPixels = 1 << 14;
    constexpr size_t kMaxCount = 13;
    constexpr size_t kMaxOffset = 4;
    constexpr size_t kGuard = 6;
    const Color32 guard_color(9, 8, 7, 6);
    Lcg rng{78u};
    std::vector<Color32> src(kPixels);
    std::vector<Color32> dst(kPixels);
    for (size_t i = 0; i < kPixels; ++i) {
        src[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), MixedAlpha(rng));
        dst[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), MixedAlpha(rng));
    }
    for (BlendMode mode : kAllModes) {
        for (float opacity : kOpacities) {
            ExpectSameModeRow(mode, dst, src, opacity);
        }
        for (size_t offset = 0; offset < kMaxOffset; ++offset) {
            for (size_t count = 0; count <= kMaxCount; ++count) {
                const size_t total = offset + count + kGuard;
                std::vector<Color32> expected(dst.begin(), dst.begin() + static_cast<std::ptrdiff_t>(total));
                for (size_t i = 0; i < total; ++i) {
                    const bool outside = (i < offset || i >= offset + count);
                    expected[i] = outside ? guard_color : expected[i];
                }
                std::vector<Color32> actual = expected;
                BlendModeRowReference(mode, expected.data() + offset, src.data() + offset, count, 0.6f);
                BlendModeRow(mode, actual.data() + offset, src.data() + offset, count, 0.6f);
                assert(SameBytes(expected, actual));
                assert(count != 0 || actual[offset] == guard_color);
            }
        }
        // Opacidade zero não muda nada.
        std::vector<Color32> untouched = dst;
        BlendModeRow(mode, untouched.data(), src.data(), kPixels, 0.0f);
        assert(SameBytes(untouched, dst));
    }
    std::cout << "Teste 4: alfas misturados, sobras e começos, em todos os modos. OK" << std::endl;
}

struct RowSources {
    std::vector<Color32> pixels;
    std::vector<Color32> mask;
    std::vector<Color32> clip;
};

TileRef MakeRef(const RowSources& sources, BlendMode mode, float opacity, bool use_mask, bool use_clip,
                bool use_color) {
    TileRef ref;
    ref.pixels = sources.pixels.data();
    ref.mask_pixels = use_mask ? sources.mask.data() : nullptr;
    ref.clip_pixels = use_clip ? sources.clip.data() : nullptr;
    ref.mode = mode;
    ref.opacity = opacity;
    ref.has_layer_color = use_color;
    ref.layer_color = Color32(200, 40, 40, 255);
    ref.sub_color = Color32(250, 240, 230, 255);
    return ref;
}

// Teste 5: a linha preparada (cor de camada, máscara, recorte) sai igual à de referência, em todo
// par (alfa, fator) e com sobras.
void TestPreparedRowMatchesReference() {
    const size_t pixels = static_cast<size_t>(kLevels) * kLevels;
    RowSources sources;
    sources.pixels.resize(pixels);
    sources.mask.resize(pixels);
    sources.clip.resize(pixels);
    Lcg rng{11u};
    for (int alpha = 0; alpha < kLevels; ++alpha) {
        for (int factor = 0; factor < kLevels; ++factor) {
            const size_t i = static_cast<size_t>(alpha) * kLevels + static_cast<size_t>(factor);
            sources.pixels[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(alpha));
            sources.mask[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(factor));
            sources.clip[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), static_cast<uint8_t>(kLevels - 1 - factor));
        }
    }
    constexpr size_t kOddCount = 251;   // sobra de 3 pixels no fim
    for (int combo = 1; combo < 8; ++combo) {
        const TileRef ref = MakeRef(sources, BlendMode::Normal, 1.0f, (combo & 1) != 0, (combo & 2) != 0,
                                    (combo & 4) != 0);
        for (size_t row = 0; row < static_cast<size_t>(kLevels); ++row) {
            for (const size_t count : {static_cast<size_t>(kLevels), kOddCount}) {
                std::vector<Color32> expected(count);
                std::vector<Color32> actual(count);
                PrepareLayerRowReference(ref, row * kLevels, count, expected.data());
                PrepareLayerRow(ref, row * kLevels, count, actual.data());
                assert(SameBytes(expected, actual));
            }
        }
    }
    std::cout << "Teste 5: linha preparada igual à referência em todo par (alfa, fator). OK" << std::endl;
}

// Teste 6: compor uma linha com máscara, recorte e cor de camada dá o mesmo que a conta de antes
// (decidir e mesclar pixel a pixel), em todos os modos e combinações.
void TestLayerRowMatchesOldPath() {
    constexpr size_t kRows = 12;
    RowSources sources;
    sources.pixels.resize(Tile::PIXEL_COUNT);
    sources.mask.resize(Tile::PIXEL_COUNT);
    sources.clip.resize(Tile::PIXEL_COUNT);
    std::vector<Color32> accum(Tile::PIXEL_COUNT);
    Lcg rng{404u};
    for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
        sources.pixels[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), MixedAlpha(rng));
        sources.mask[i] = Color32(0, 0, 0, MixedAlpha(rng));
        sources.clip[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), MixedAlpha(rng));
        accum[i] = Color32(rng.Byte(), rng.Byte(), rng.Byte(), MixedAlpha(rng));
    }
    const struct { size_t first; size_t count; } spans[] = {{0, Tile::SIZE}, {3, 250}, {17, 1}, {100, 37}};
    for (BlendMode mode : kAllModes) {
        for (int combo = 0; combo < 8; ++combo) {
            for (const float opacity : {1.0f, 0.6f, 0.01f, 1.5f}) {
                // Sem máscara, recorte nem cor, a referência do Normal é a linha (que copia a origem
                // opaca com opacidade >= 1), não a conta pixel a pixel: acima de 1 as duas diferem,
                // e isso já era assim.
                if (combo == 0 && opacity > 1.0f) {
                    continue;
                }
                const TileRef ref = MakeRef(sources, mode, opacity, (combo & 1) != 0, (combo & 2) != 0,
                                            (combo & 4) != 0);
                for (const auto& span : spans) {
                    std::vector<Color32> expected = accum;
                    std::vector<Color32> actual = accum;
                    for (size_t row = 0; row < kRows; ++row) {
                        const size_t row_offset = row * Tile::SIZE;
                        BlendLayerRowReference(ref, expected.data(), row_offset, span.first, span.count);
                        BlendLayerRow(ref, actual.data(), row_offset, span.first, span.count);
                    }
                    assert(SameBytes(expected, actual));
                }
            }
        }
    }
    std::cout << "Teste 6: linha com máscara/recorte/cor igual à conta de antes, em todos os modos. OK"
              << std::endl;
}

} // namespace

// Teste 7: nos modos de luz (Adição, Sombra, Subexposição, Luz linear) a opacidade escala o efeito
// antes do corte, como no SAI. Fundo 200 e origem branca em Luz linear a 31%: 200 + 0,31 * 255 passa
// de 255 e satura (cortar antes daria 200 + 0,31 * (255 - 200) = 217); a Adição faz o mesmo.
// Subexposição de 100 com 200 a 50%: 100 * 255 / (255 - 100) = 164,5. Sombra preta a 50% sobre 100:
// 100 - 0,5 * 255 fica abaixo de 0 (cortar antes daria a metade, 50).
void TestLightModesFadeBeforeClamp() {
    constexpr uint8_t kBase = 200;
    constexpr float kShineOpacity = 0.31f;
    const Color32 lit = BlendMath::Blend(Color32(kBase, kBase, kBase, 255), Color32(255, 255, 255, 255),
                                         BlendMode::LinearLight, kShineOpacity);
    assert(lit.r == 255 && lit.a == 255);

    const Color32 grey_lit = BlendMath::Blend(Color32(kBase, kBase, kBase, 255), Color32(128, 128, 128, 255),
                                              BlendMode::LinearLight, 1.0f);
    assert(grey_lit.r == kBase + 1);   // 128 é o neutro (o meio exato é 127,5)

    constexpr uint8_t kDodgeBase = 100;
    constexpr uint8_t kDodgeSource = 200;
    constexpr float kHalf = 0.5f;
    const Color32 dodged = BlendMath::Blend(Color32(kDodgeBase, kDodgeBase, kDodgeBase, 255),
                                            Color32(kDodgeSource, kDodgeSource, kDodgeSource, 255),
                                            BlendMode::ColorDodge, kHalf);
    assert(dodged.r == 165);

    const Color32 added = BlendMath::Blend(Color32(kBase, kBase, kBase, 255), Color32(255, 255, 255, 255),
                                           BlendMode::Luminosity, kShineOpacity);
    assert(added.r == 255);
    const Color32 shaded = BlendMath::Blend(Color32(kDodgeBase, kDodgeBase, kDodgeBase, 255),
                                            Color32(0, 0, 0, 255), BlendMode::Shade, kHalf);
    assert(shaded.r == 0);
    const Color32 white_shade = BlendMath::Blend(Color32(kDodgeBase, kDodgeBase, kDodgeBase, 255),
                                                 Color32(255, 255, 255, 255), BlendMode::Shade, 1.0f);
    assert(white_shade.r == kDodgeBase);   // branco é o neutro da Sombra
    (void)added;
    (void)shaded;
    (void)white_shade;
    (void)lit;
    (void)grey_lit;
    (void)dodged;
}

// Teste 8: Matiz. Azul puro sobre vermelho puro: a matiz azul com a saturação (255) e a luminância
// (0,299 * 255) do vermelho. (0, 0, 255) + (76,245 - 29,07) passa de 255 no azul e volta para dentro
// mantendo a luminância: r = g = 76,245 - 29,07 * 178,755 / 225,98 = 53,25, b = 255.
// Origem cinza (sem matiz) vira cinza com a luminância do destino; destino cinza tira a saturação.
void TestHue() {
    const Color32 blue_on_red = BlendMath::Blend(Color32(255, 0, 0, 255), Color32(0, 0, 255, 255),
                                                 BlendMode::Hue, 1.0f);
    assert(blue_on_red.r == 53 && blue_on_red.g == 53 && blue_on_red.b == 255 && blue_on_red.a == 255);

    constexpr uint8_t kGrey = 90;
    const Color32 grey_source = BlendMath::Blend(Color32(255, 0, 0, 255), Color32(kGrey, kGrey, kGrey, 255),
                                                 BlendMode::Hue, 1.0f);
    assert(grey_source.r == 76 && grey_source.g == 76 && grey_source.b == 76);   // 0,299 * 255

    const Color32 on_grey = BlendMath::Blend(Color32(kGrey, kGrey, kGrey, 255), Color32(0, 0, 255, 255),
                                             BlendMode::Hue, 1.0f);
    assert(on_grey.r == kGrey && on_grey.g == kGrey && on_grey.b == kGrey);

    // Destino meio coberto: metade do resultado é a origem pura e metade a mistura; vazio, só a origem.
    constexpr uint8_t kHalfAlpha = 128;
    for (const BlendMode mode : {BlendMode::Hue, BlendMode::Color}) {
        const Color32 source(0, 0, 255, 255);
        const Color32 full = BlendMath::Blend(Color32(255, 0, 0, 255), source, mode, 1.0f);
        const Color32 half = BlendMath::Blend(Color32(255, 0, 0, kHalfAlpha), source, mode, 1.0f);
        assert(std::abs(half.r - full.r / 2) <= 1 && half.a == 255);
        assert(BlendMath::Blend(Color32::Transparent(), source, mode, 1.0f) == source);
        (void)full;
        (void)half;
    }
    // Cor: azul puro sobre cinza 90 guarda a luminância do cinza (cortar o canal daria 61, 61, 255 = 83).
    const Color32 blue_on_grey = BlendMath::Blend(Color32(kGrey, kGrey, kGrey, 255), Color32(0, 0, 255, 255),
                                                  BlendMode::Color, 1.0f);
    assert(std::abs(BlendMath::Luma(blue_on_grey.r, blue_on_grey.g, blue_on_grey.b) - kGrey) < 1.0f);
    assert(blue_on_grey.b == 255 && blue_on_grey.r == blue_on_grey.g);
    (void)blue_on_grey;
    (void)blue_on_red;
    (void)grey_source;
    (void)on_grey;
}

// Teste 9: Dissolver. A cobertura vira a fração de pontos opacos, com a cor da origem intacta, no mesmo
// lugar toda vez; e um trecho da linha dá o mesmo que a linha inteira.
void TestDissolve() {
    constexpr int kPercent = 100;
    std::vector<Color32> layer(Tile::PIXEL_COUNT, Color32(10, 200, 30, 128));
    TileRef ref{};
    ref.pixels = layer.data();
    ref.mode = BlendMode::Dissolve;
    for (const float opacity : {1.0f, 0.5f}) {
        ref.opacity = opacity;
        std::vector<Color32> whole(Tile::PIXEL_COUNT, Color32(0, 0, 0, 255));
        std::vector<Color32> pieces = whole;
        size_t shown = 0;
        for (size_t row = 0; row < Tile::SIZE; ++row) {
            BlendLayerRow(ref, whole.data(), row * Tile::SIZE);
            BlendLayerRow(ref, pieces.data(), row * Tile::SIZE, 0, 101);
            BlendLayerRow(ref, pieces.data(), row * Tile::SIZE, 101, Tile::SIZE - 101);
        }
        for (const Color32 c : whole) {
            assert(c == Color32(0, 0, 0, 255) || c == Color32(10, 200, 30, 255));
            shown += c.g == 200;
        }
        const int percent = static_cast<int>(shown * kPercent / Tile::PIXEL_COUNT);
        assert(std::abs(percent - static_cast<int>(opacity * 50)) <= 1);
        assert(SameBytes(whole, pieces));
    }
    ref.opacity = 1.0f;
    std::fill(layer.begin(), layer.end(), Color32(1, 2, 3, 255));
    std::vector<Color32> solid(Tile::PIXEL_COUNT);
    BlendLayerRow(ref, solid.data(), 0);
    for (size_t i = 0; i < Tile::SIZE; ++i) {
        assert(solid[i] == layer[i]);   // opaco não perde nenhum ponto
    }
    std::cout << "Teste 9: Dissolver. OK" << std::endl;
}

int main(int, char**) {
    TestFastModesAreFast();
    TestEveryChannelPair();
    TestEveryAlphaPair();
    TestMixedGroupsAndTails();
    TestPreparedRowMatchesReference();
    TestLayerRowMatchesOldPath();
    TestLightModesFadeBeforeClamp();
    TestHue();
    TestDissolve();
    std::cout << "BlendRowModes: todos os testes passaram." << std::endl;
    return 0;
}
