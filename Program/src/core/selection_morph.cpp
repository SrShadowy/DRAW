// Borda da seleção: expandir (dilatar) e encolher (erodir). Fica num arquivo próprio (G5).
//
// Retângulo é ajustado direto na caixa — expandir/anexar com canto reto não precisa de máscara.
// Com "arredondar canto" o retângulo vira máscara de retângulo redondo. Laço/varinha já são
// máscara e passam por morfologia: quadrado sem arredondar, disco com arredondar (os cantos
// convexos ficam redondos). Nada aqui conhece Qt.

#include "selection.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Draw {

namespace {

constexpr Color32 kSelectedPixel(255, 255, 255, 255);
constexpr int32_t kNoRowTag = INT32_MIN;

RectI ClipToCanvas(const RectI& rect, int32_t canvas_w, int32_t canvas_h) noexcept {
    const int32_t x0 = std::clamp(rect.x0, 0, canvas_w);
    const int32_t y0 = std::clamp(rect.y0, 0, canvas_h);
    const int32_t x1 = std::clamp(rect.x1, 0, canvas_w);
    const int32_t y1 = std::clamp(rect.y1, 0, canvas_h);
    return RectI(x0, y0, std::max(x0, x1), std::max(y0, y1));
}

// Meia-largura do disco por |dy|: maior w com w² + dy² ≤ r² (pixels inteiros, como no balde).
std::vector<int32_t> DiskHalfWidths(int32_t radius) {
    std::vector<int32_t> half(static_cast<size_t>(2 * radius + 1), 0);
    for (int32_t dy = -radius; dy <= radius; ++dy) {
        int32_t w = 0;
        while ((w + 1) * (w + 1) + dy * dy <= radius * radius) {
            ++w;
        }
        half[static_cast<size_t>(dy + radius)] = w;
    }
    return half;
}

// Ponto dentro do retângulo de cantos arredondados (raio limitado à metade do menor lado).
// A comparação usa o centro do pixel e raios dobrados para continuar inteira.
bool RoundedRectPixel(const RectI& box, int32_t radius, int32_t x, int32_t y) noexcept {
    if (!box.Contains(x, y)) {
        return false;
    }
    const int32_t r = std::min(radius, std::min(box.Width(), box.Height()) / 2);
    if (r <= 0) {
        return true;
    }
    const bool left = x < box.x0 + r;
    const bool right = x >= box.x1 - r;
    const bool top = y < box.y0 + r;
    const bool bottom = y >= box.y1 - r;
    if ((!left && !right) || (!top && !bottom)) {
        return true;   // fora das quatro quinas
    }
    const int32_t cx = left ? box.x0 + r : box.x1 - r;
    const int32_t cy = top ? box.y0 + r : box.y1 - r;
    const int64_t dx2 = 2 * static_cast<int64_t>(x - cx) + 1;
    const int64_t dy2 = 2 * static_cast<int64_t>(y - cy) + 1;
    const int64_t rr = 2 * static_cast<int64_t>(r);
    return dx2 * dx2 + dy2 * dy2 <= rr * rr;
}

// Máscara da seleção (alfa > 0) copiada para 1 byte/pixel, já restrita a `region`.
// Lê por ladrilho (nenhum GetPixel dentro do laço de pixel).
std::vector<uint8_t> ReadMaskBytes(const Selection& sel, const RectI& region) {
    const int32_t w = region.Width();
    const int32_t h = region.Height();
    std::vector<uint8_t> bytes(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    if (w <= 0 || h <= 0) {
        return bytes;
    }
    for (const auto& [key, tile] : sel.MaskGrid().Tiles()) {
        if (!tile) {
            continue;
        }
        const int32_t tile_x0 = SparseGrid::KeyToTileX(key) * Tile::SIZE;
        const int32_t tile_y0 = SparseGrid::KeyToTileY(key) * Tile::SIZE;
        const int32_t x0 = std::max(region.x0, tile_x0);
        const int32_t x1 = std::min(region.x1, tile_x0 + Tile::SIZE);
        const int32_t y0 = std::max(region.y0, tile_y0);
        const int32_t y1 = std::min(region.y1, tile_y0 + Tile::SIZE);
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        const Color32* src = tile->Data();
        for (int32_t y = y0; y < y1; ++y) {
            uint8_t* dst = bytes.data() + static_cast<size_t>(y - region.y0) * w + (x0 - region.x0);
            const Color32* row = src + static_cast<size_t>(y - tile_y0) * Tile::SIZE + (x0 - tile_x0);
            for (int32_t x = 0; x < x1 - x0; ++x) {
                dst[x] = row[x].a > 0 ? 1 : 0;
            }
        }
    }
    return bytes;
}

// Quadrado (2r+1)² separável: duas passadas de janela deslizante, O(área).
std::vector<uint8_t> MorphSquare(const std::vector<uint8_t>& src,
                                 const RectI& region,
                                 const RectI& dst,
                                 int32_t radius,
                                 bool grow) {
    const int32_t w = region.Width();
    const int32_t h = region.Height();
    const int32_t side = 2 * radius + 1;

    std::vector<uint8_t> horizontal(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    for (int32_t y = 0; y < h; ++y) {
        const uint8_t* row = src.data() + static_cast<size_t>(y) * w;
        uint8_t* out = horizontal.data() + static_cast<size_t>(y) * w;
        int32_t count = 0;
        for (int32_t x = 0; x <= std::min(radius, w - 1); ++x) {
            count += row[x];
        }
        for (int32_t x = 0; x < w; ++x) {
            out[x] = grow ? (count > 0) : (count == side);
            if (x + radius + 1 < w) {
                count += row[x + radius + 1];
            }
            if (x - radius >= 0) {
                count -= row[x - radius];
            }
        }
    }

    std::vector<uint8_t> out(static_cast<size_t>(dst.Width()) * static_cast<size_t>(dst.Height()), 0);
    std::vector<int32_t> column(static_cast<size_t>(w), 0);
    for (int32_t x = 0; x < w; ++x) {
        for (int32_t y = 0; y <= std::min(radius, h - 1); ++y) {
            column[x] += horizontal[static_cast<size_t>(y) * w + x];
        }
    }
    for (int32_t y = 0; y < h; ++y) {
        const int32_t out_y = region.y0 + y - dst.y0;
        if (out_y >= 0 && out_y < dst.Height()) {
            for (int32_t x = 0; x < w; ++x) {
                const int32_t out_x = region.x0 + x - dst.x0;
                if (out_x < 0 || out_x >= dst.Width()) {
                    continue;
                }
                const bool on = grow ? (column[x] > 0) : (column[x] == side);
                out[static_cast<size_t>(out_y) * dst.Width() + out_x] = on ? 1 : 0;
            }
        }
        for (int32_t x = 0; x < w; ++x) {
            if (y + radius + 1 < h) {
                column[x] += horizontal[static_cast<size_t>(y + radius + 1) * w + x];
            }
            if (y - radius >= 0) {
                column[x] -= horizontal[static_cast<size_t>(y - radius) * w + x];
            }
        }
    }
    return out;
}

// Disco: para cada pixel avaliado, existe fonte a ≤ r px? As linhas guardam a distância
// horizontal à fonte mais próxima (anel de 2r+1 linhas, como o MorphFillMask do balde).
// `square` é o resultado do quadrado de mesmo raio em `dst`: o disco cabe no quadrado, então fora
// da dilatação quadrada não há fonte (crescer = 0) e dentro da erosão quadrada também não
// (encolher = 1). Só a faixa da borda paga a busca nas 2r+1 linhas.
std::vector<uint8_t> MorphDisk(const std::vector<uint8_t>& src,
                               const std::vector<uint8_t>& square,
                               const RectI& region,
                               const RectI& dst,
                               int32_t radius,
                               bool grow,
                               int32_t canvas_w,
                               int32_t canvas_h) {
    const int32_t w = region.Width();
    const std::vector<int32_t> half = DiskHalfWidths(radius);
    const int32_t ring_rows = 2 * radius + 1;
    const int32_t cap = radius + 1;
    std::vector<int32_t> ring(static_cast<size_t>(ring_rows) * static_cast<size_t>(w), cap);
    std::vector<int32_t> tag(static_cast<size_t>(ring_rows), kNoRowTag);

    const auto is_source = [&](int32_t x, int32_t y) -> bool {
        const bool selected = src[static_cast<size_t>(y - region.y0) * w + (x - region.x0)] != 0;
        return grow ? selected : !selected;
    };
    const auto row_distance = [&](int32_t y) -> const int32_t* {
        const size_t slot = static_cast<size_t>(((y % ring_rows) + ring_rows) % ring_rows);
        int32_t* row = ring.data() + slot * static_cast<size_t>(w);
        if (tag[slot] == y) {
            return row;
        }
        tag[slot] = y;
        int32_t distance = cap;
        for (int32_t x = 0; x < w; ++x) {
            distance = is_source(region.x0 + x, y) ? 0 : std::min(distance + 1, cap);
            row[x] = distance;
        }
        distance = cap;
        for (int32_t x = w - 1; x >= 0; --x) {
            distance = (row[x] == 0) ? 0 : std::min(distance + 1, cap);
            row[x] = std::min(row[x], distance);
        }
        return row;
    };
    const auto near_source = [&](int32_t x, int32_t y) -> bool {
        if (!grow && (x < radius || x >= canvas_w - radius ||
                      y < radius || y >= canvas_h - radius)) {
            // Fora do canvas conta como fora da seleção: encolher afasta também da borda.
            return true;
        }
        for (int32_t dy = -radius; dy <= radius; ++dy) {
            const int32_t yy = y + dy;
            if (yy < region.y0 || yy >= region.y1) {
                continue;
            }
            if (row_distance(yy)[x - region.x0] <= half[static_cast<size_t>(dy + radius)]) {
                return true;
            }
        }
        return false;
    };

    std::vector<uint8_t> out(static_cast<size_t>(dst.Width()) * static_cast<size_t>(dst.Height()), 0);
    for (int32_t y = dst.y0; y < dst.y1; ++y) {
        for (int32_t x = dst.x0; x < dst.x1; ++x) {
            const size_t out_index = static_cast<size_t>(y - dst.y0) * dst.Width() + (x - dst.x0);
            const bool square_on = square[out_index] != 0;
            if (grow != square_on) {
                // Crescer fora da dilatação quadrada, ou encolher dentro da erosão quadrada: o
                // quadrado já decidiu, e o disco (contido nele) dá o mesmo resultado.
                out[out_index] = square_on ? 1 : 0;
                continue;
            }
            const bool selected = src[static_cast<size_t>(y - region.y0) * w + (x - region.x0)] != 0;
            // Crescer mantém o que já está selecionado; encolher não liga o que está fora. Só o
            // resto precisa procurar fonte nas 2r+1 linhas vizinhas.
            const bool on = grow ? (selected || near_source(x, y))
                                 : (selected && !near_source(x, y));
            out[out_index] = on ? 1 : 0;
        }
    }
    return out;
}

// Bytes ligados → máscara da seleção, com a caixa apertada ao conteúdo.
void ApplyBytes(Selection& sel, const RectI& box, const std::vector<uint8_t>& bits) {
    const int32_t w = box.Width();
    const int32_t h = box.Height();
    RectI tight;
    for (int32_t y = 0; y < h; ++y) {
        const uint8_t* row = bits.data() + static_cast<size_t>(y) * w;
        for (int32_t x = 0; x < w; ++x) {
            if (row[x] != 0) {
                tight.ExpandToInclude(box.x0 + x, box.y0 + y);
            }
        }
    }
    if (tight.IsEmpty()) {
        sel.Clear();
        return;
    }

    SparseGrid grid;
    for (int32_t ty = tight.y0 / Tile::SIZE; ty <= (tight.y1 - 1) / Tile::SIZE; ++ty) {
        for (int32_t tx = tight.x0 / Tile::SIZE; tx <= (tight.x1 - 1) / Tile::SIZE; ++tx) {
            const int32_t tile_x0 = tx * Tile::SIZE;
            const int32_t tile_y0 = ty * Tile::SIZE;
            const int32_t x0 = std::max(tight.x0, tile_x0);
            const int32_t x1 = std::min(tight.x1, tile_x0 + Tile::SIZE);
            const int32_t y0 = std::max(tight.y0, tile_y0);
            const int32_t y1 = std::min(tight.y1, tile_y0 + Tile::SIZE);
            const auto has_pixel = [&](int32_t y) {
                const uint8_t* row = bits.data() + static_cast<size_t>(y - box.y0) * w + (x0 - box.x0);
                return std::any_of(row, row + (x1 - x0), [](uint8_t v) { return v != 0; });
            };
            bool any = false;
            for (int32_t y = y0; y < y1 && !any; ++y) {
                any = has_pixel(y);
            }
            if (!any) {
                continue;
            }
            Tile* tile = grid.GetOrCreateTile(tx, ty);
            for (int32_t y = y0; y < y1; ++y) {
                Color32* dst = tile->Data() + static_cast<size_t>(y - tile_y0) * Tile::SIZE + (x0 - tile_x0);
                const uint8_t* row = bits.data() + static_cast<size_t>(y - box.y0) * w + (x0 - box.x0);
                for (int32_t x = 0; x < x1 - x0; ++x) {
                    dst[x] = row[x] ? kSelectedPixel : Color32::Transparent();
                }
            }
            tile->MarkDirty();
        }
    }
    sel.SelectMask(std::move(grid), tight);
}

void MorphRect(Selection& sel, int32_t delta, bool round_corner,
               int32_t canvas_w, int32_t canvas_h) {
    const RectI expanded = sel.Bounds().Expanded(delta);
    if (expanded.IsEmpty()) {
        sel.Clear();
        return;
    }
    const RectI box = ClipToCanvas(expanded, canvas_w, canvas_h);
    if (box.IsEmpty()) {
        sel.Clear();
        return;
    }
    if (!round_corner) {
        sel.SelectRect(box);
        return;
    }

    const int32_t radius = std::abs(delta);
    const int32_t w = box.Width();
    const int32_t h = box.Height();
    std::vector<uint8_t> bits(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    for (int32_t y = 0; y < h; ++y) {
        uint8_t* row = bits.data() + static_cast<size_t>(y) * w;
        for (int32_t x = 0; x < w; ++x) {
            row[x] = RoundedRectPixel(box, radius, box.x0 + x, box.y0 + y) ? 1 : 0;
        }
    }
    ApplyBytes(sel, box, bits);
}

void MorphMask(Selection& sel, int32_t delta, bool round_corner,
               int32_t canvas_w, int32_t canvas_h) {
    const bool grow = delta > 0;
    const int32_t radius = std::abs(delta);
    const RectI dst = ClipToCanvas(grow ? sel.Bounds().Expanded(radius) : sel.Bounds(),
                                   canvas_w, canvas_h);
    if (dst.IsEmpty()) {
        sel.Clear();
        return;
    }
    // Crescer: toda fonte mora dentro de bounds, que já cabe em dst. Encolher: o anel de `radius`
    // fora de dst é o "não selecionado" que a erosão precisa ver (dentro do canvas).
    const RectI region = grow ? dst : ClipToCanvas(dst.Expanded(radius), canvas_w, canvas_h);
    if (region.IsEmpty()) {
        sel.Clear();
        return;
    }

    const std::vector<uint8_t> bytes = ReadMaskBytes(sel, region);
    const std::vector<uint8_t> square = MorphSquare(bytes, region, dst, radius, grow);
    if (!round_corner) {
        ApplyBytes(sel, dst, square);
        return;
    }
    ApplyBytes(sel, dst, MorphDisk(bytes, square, region, dst, radius, grow, canvas_w, canvas_h));
}

} // namespace

void Selection::Morph(int32_t delta_px, bool round_corner, int32_t canvas_w, int32_t canvas_h) {
    if (kind_ == SelectionKind::None || delta_px == 0 || canvas_w <= 0 || canvas_h <= 0) {
        return;
    }
    const int32_t delta = std::clamp(delta_px, -kMaxSelectionMorphPx, kMaxSelectionMorphPx);
    if (kind_ == SelectionKind::Rect) {
        MorphRect(*this, delta, round_corner, canvas_w, canvas_h);
    } else {
        MorphMask(*this, delta, round_corner, canvas_w, canvas_h);
    }
}

} // namespace Draw
