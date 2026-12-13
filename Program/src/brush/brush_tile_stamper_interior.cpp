// BrushTileStamper — miolo do carimbo do modo Cor: ladrilho inteiro dentro do carimbo, com a mesma
// tinta e o mesmo alfa em todos os pixels. Separado de brush_tile_stamper.cpp (teto G5).
#include "brush_tile_stamper.hpp"
#include "brush_tile_stamper_math.hpp"
#include <array>
#include <bit>

namespace Draw {

namespace {

// Miolo do carimbo: tinta e alfa são os mesmos em todos os pixels, então o resultado só depende da
// cor que já estava lá e do dither do pixel. A mistura (destino transparente recebe a tinta pura;
// senão out_a = src_a + da·(1 − src_a), t = src_a / out_a e cada canal anda t em direção à tinta)
// fica separada em três partes: o que depende só do alfa de destino (tabela por ladrilho), o que
// depende da cor de destino (reaproveitado enquanto o pixel seguinte tiver a mesma cor) e o dither
// (por pixel). A ordem das operações em ponto flutuante é a de sempre: os bytes não mudam
// (tests/test_large_dab_golden.cpp).

// O que a mistura calcula a partir do alfa de destino (1 a 255).
struct InteriorAlphaEntry {
    double t = 0;                 // src_a / out_a
    PreparedChannel alpha;        // out_a × 255, pronto para quantizar
    bool composes = false;        // out_a acima do mínimo; senão o pixel fica como está
};

struct InteriorAlphaTable {
    std::array<InteriorAlphaEntry, 256> by_alpha;
    // Destino transparente: tinta pura com o alfa do carimbo.
    PreparedChannel empty_r;
    PreparedChannel empty_g;
    PreparedChannel empty_b;
    PreparedChannel empty_a;
};

void BuildInteriorAlphaTable(const DabContext& ctx, double src_a, InteriorAlphaTable& table) noexcept {
    const double inv_src_a = 1.0 - src_a;
    for (int alpha = 1; alpha < 256; ++alpha) {
        InteriorAlphaEntry& entry = table.by_alpha[static_cast<size_t>(alpha)];
        const double da = static_cast<double>(alpha) * kInvChannelMax;
        const double inv = da * inv_src_a;
        const double out_a = src_a + inv;
        entry.composes = out_a > kMinComposeAlpha;
        if (entry.composes) {
            entry.t = src_a / out_a;
            entry.alpha = PrepareChannel(out_a * kChannelMax);
        }
    }
    table.empty_r = PrepareChannel(ctx.ink_r);
    table.empty_g = PrepareChannel(ctx.ink_g);
    table.empty_b = PrepareChannel(ctx.ink_b);
    table.empty_a = PrepareChannel(src_a * kChannelMax);
}

// Resultado da mistura para UMA cor de destino, antes do dither.
struct InteriorBlend {
    PreparedChannel r;
    PreparedChannel g;
    PreparedChannel b;
    PreparedChannel a;
    bool composes = true;
    bool all_exact = false;   // nenhum canal depende do dither: a cor final é uma só
    Color32 exact_color;
};

[[nodiscard]] InteriorBlend PrepareInteriorBlend(const DabContext& ctx, const InteriorAlphaTable& table,
                                                 Color32 dst) noexcept {
    InteriorBlend blend;
    if (dst.a == 0) {
        blend.r = table.empty_r;
        blend.g = table.empty_g;
        blend.b = table.empty_b;
        blend.a = table.empty_a;
    } else {
        const InteriorAlphaEntry& entry = table.by_alpha[dst.a];
        blend.composes = entry.composes;
        if (!blend.composes) {
            return blend;
        }
        blend.r = PrepareChannel(dst.r + (ctx.ink_r - dst.r) * entry.t);
        blend.g = PrepareChannel(dst.g + (ctx.ink_g - dst.g) * entry.t);
        blend.b = PrepareChannel(dst.b + (ctx.ink_b - dst.b) * entry.t);
        blend.a = entry.alpha;
    }
    blend.all_exact = blend.r.exact && blend.g.exact && blend.b.exact && blend.a.exact;
    blend.exact_color = Color32(blend.r.exact_value, blend.g.exact_value, blend.b.exact_value, blend.a.exact_value);
    return blend;
}

// Mistura já calculada para as cores de destino vistas há pouco. Tinta acumulada por carimbos
// anteriores fica pontilhada pelo dither (poucas cores vizinhas se alternando), e pintura chapada
// repete a mesma cor: nos dois casos a conta por cor sai da tabela e sobra só o dither por pixel.
// Mapeamento direto pelo hash da cor; colisão só custa recalcular.
struct InteriorBlendCache {
    static constexpr uint32_t kSlotBits = 8;
    static constexpr uint32_t kSlots = 1u << kSlotBits;
    static constexpr uint32_t kHashMultiplier = 0x9E3779B1u;
    static constexpr uint32_t kKeyBits = 32;

    std::array<uint32_t, kSlots> keys;
    std::array<uint8_t, kSlots> filled{};
    std::array<InteriorBlend, kSlots> blends;

    [[nodiscard]] const InteriorBlend& Lookup(const DabContext& ctx, const InteriorAlphaTable& table,
                                              Color32 dst) noexcept {
        const uint32_t key = std::bit_cast<uint32_t>(dst);
        const uint32_t slot = (key * kHashMultiplier) >> (kKeyBits - kSlotBits);
        if (!filled[slot] || keys[slot] != key) {
            blends[slot] = PrepareInteriorBlend(ctx, table, dst);
            keys[slot] = key;
            filled[slot] = 1;
        }
        return blends[slot];
    }
};

} // namespace

bool StampFullInteriorBlended(const DabContext& ctx, const TileWorkItem& work, Color32* tile_data) {
    bool modified = false;
    InteriorAlphaTable table;
    BuildInteriorAlphaTable(ctx, ctx.dab_alpha, table);
    InteriorBlendCache cache;

    for (int32_t ly = 0; ly < Tile::SIZE; ++ly) {
        const int32_t py = work.tile_top + ly;
        const uint32_t row_seed = DitherRowSeed(py, ctx.dab_index);
        Color32* row = tile_data + static_cast<size_t>(ly) * Tile::SIZE;

        for (int32_t lx = 0; lx < Tile::SIZE; ++lx) {
            const Color32 dst = row[lx];
            const InteriorBlend& blend = cache.Lookup(ctx, table, dst);
            if (!blend.composes) {
                continue;
            }
            Color32 out = blend.exact_color;
            if (!blend.all_exact) {
                const double dither_u = DabDitherUnitWithRowSeed(work.tile_left + lx, row_seed);
                out.r = QuantizePrepared(blend.r, dither_u);
                out.g = QuantizePrepared(blend.g, dither_u);
                out.b = QuantizePrepared(blend.b, dither_u);
                out.a = QuantizePrepared(blend.a, dither_u);
            }
            if (out != dst) {
                row[lx] = out;
                modified = true;
            }
        }
    }
    return modified;
}

} // namespace Draw
