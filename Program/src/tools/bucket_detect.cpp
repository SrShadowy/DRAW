#include "bucket_detect.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace Draw {

namespace {

struct Span {
    int32_t x1;
    int32_t x2;
    int32_t y;
    int32_t dy;
};

// Detecção: marca na máscara a região conectada cuja cor está a até `tolerance` do alvo. Lê a origem
// (camada ativa ou composição, F23c) sem escrever nada; a escrita vem depois (FillWriter), com as
// opções aplicadas à máscara.
class BucketFillCursor {
public:
    BucketFillCursor(BucketDetectionSource& source,
                     const Selection& sel,
                     FillMask& mask,
                     Color32 target,
                     int tolerance)
        : source_(source),
          sel_(sel),
          mask_(mask),
          target_(target),
          tolerance_(tolerance) {}

    // O flood-fill só visita pixels dentro de FillBounds, que é o retângulo da máscara.
    [[nodiscard]] bool IsVisited(int32_t x, int32_t y) const noexcept { return mask_.TestInside(x, y); }

    // F23d: com uma máscara permitida (a área vedada), só ela decide; ela já embute cor e seleção.
    void RestrictTo(const FillMask* allowed) noexcept { allowed_ = allowed; }

    [[nodiscard]] bool CanFill(int32_t x, int32_t y) noexcept {
        if (allowed_) {
            return allowed_->TestInside(x, y);
        }
        if (sel_.HasSelection() && !sel_.IsSelected(x, y)) {
            return false;
        }
        return WithinTolerance(ReadPixelCached(x, y), target_, tolerance_);
    }

    // O mesmo critério, marcando noutra máscara.
    [[nodiscard]] BucketFillCursor WithMask(FillMask& mask) const {
        BucketFillCursor other(source_, sel_, mask, target_, tolerance_);
        other.allowed_ = allowed_;
        return other;
    }

    void PaintSpan(int32_t x0, int32_t x1, int32_t y) noexcept {
        mask_.SetSpan(x0, x1, y);
    }

private:
    [[nodiscard]] Color32 ReadPixelCached(int32_t x, int32_t y) noexcept {
        const int32_t tx = x >> 8;
        const int32_t ty = y >> 8;
        // Também lembra o tile ausente: a detecção não cria tiles, e uma região vazia faria uma busca
        // na tabela por pixel.
        if (tx != last_rx_ || ty != last_ry_) {
            last_rx_ = tx;
            last_ry_ = ty;
            read_tile_ = source_.TileData(tx, ty);
        }
        if (!read_tile_) {
            return Color32::Transparent();
        }
        return read_tile_[static_cast<size_t>(y & 255) * Tile::SIZE + static_cast<size_t>(x & 255)];
    }

    BucketDetectionSource& source_;
    const Selection& sel_;
    FillMask& mask_;
    Color32 target_;
    int tolerance_;
    const FillMask* allowed_ = nullptr;

    const Color32* read_tile_ = nullptr;
    int32_t last_rx_ = -999999;
    int32_t last_ry_ = -999999;
};

void FillSeedRow(const FillBounds& bounds,
                 BucketFillCursor& cursor,
                 int32_t start_x,
                 int32_t start_y,
                 std::vector<Span>& stack) {
    int32_t x1 = start_x;
    while (x1 > bounds.min_x && cursor.CanFill(x1 - 1, start_y)) {
        --x1;
    }
    int32_t x2 = start_x;
    while (x2 < bounds.max_x && cursor.CanFill(x2 + 1, start_y)) {
        ++x2;
    }

    cursor.PaintSpan(x1, x2, start_y);

    if (start_y > bounds.min_y) {
        stack.push_back({x1, x2, start_y - 1, -1});
    }
    if (start_y < bounds.max_y) {
        stack.push_back({x1, x2, start_y + 1, 1});
    }
}

void ProcessFloodSpan(const FillBounds& bounds,
                      BucketFillCursor& cursor,
                      const Span& span,
                      std::vector<Span>& stack) {
    const int32_t y = span.y;
    for (int32_t x = span.x1; x <= span.x2; ++x) {
        if (cursor.IsVisited(x, y) || !cursor.CanFill(x, y)) {
            continue;
        }

        int32_t lx = x;
        while (lx > bounds.min_x && !cursor.IsVisited(lx - 1, y) && cursor.CanFill(lx - 1, y)) {
            --lx;
        }
        int32_t rx = x;
        while (rx < bounds.max_x && !cursor.IsVisited(rx + 1, y) && cursor.CanFill(rx + 1, y)) {
            ++rx;
        }

        cursor.PaintSpan(lx, rx, y);

        if (y + span.dy >= bounds.min_y && y + span.dy <= bounds.max_y) {
            stack.push_back({lx, rx, y + span.dy, span.dy});
        }
        if (y - span.dy >= bounds.min_y && y - span.dy <= bounds.max_y) {
            if (lx < span.x1) {
                stack.push_back({lx, span.x1 - 1, y - span.dy, -span.dy});
            }
            if (rx > span.x2) {
                stack.push_back({span.x2 + 1, rx, y - span.dy, -span.dy});
            }
        }

        x = rx;
    }
}

void Flood(const FillBounds& bounds, BucketFillCursor& cursor, int32_t start_x, int32_t start_y) {
    std::vector<Span> stack;
    stack.reserve(4096);
    FillSeedRow(bounds, cursor, start_x, start_y, stack);
    while (!stack.empty()) {
        const Span span = stack.back();
        stack.pop_back();
        ProcessFloodSpan(bounds, cursor, span, stack);
    }
}

// Tudo o que o balde aceitaria pintar (cor dentro da tolerância e seleção), conectado ou não.
FillMask BuildFillableMask(const FillBounds& bounds, BucketFillCursor& cursor) {
    FillMask fillable(bounds.min_x, bounds.min_y, bounds.width, bounds.max_y - bounds.min_y + 1);
    for (int32_t y = bounds.min_y; y <= bounds.max_y; ++y) {
        int32_t x = bounds.min_x;
        while (x <= bounds.max_x) {
            if (!cursor.CanFill(x, y)) {
                ++x;
                continue;
            }
            const int32_t run_start = x;
            while (x <= bounds.max_x && cursor.CanFill(x, y)) {
                ++x;
            }
            fillable.SetSpan(run_start, x - 1, y);
        }
    }
    return fillable;
}

// F23d — onde começar a detecção com vãos fechados: um ponto da área vedada e o raio com que vedar.
struct SealedStart {
    int32_t x = 0;
    int32_t y = 0;
    int32_t radius = 0;   // 0 = lugar estreito demais para vedar
};

// O clique perto da linha, ou numa ponta fina, cai no trecho que a vedação cobre. A partir dele, sobe
// para o meio do lugar (sempre para um pixel vizinho mais longe da linha) até caber o raio pedido. Para
// passar por uma abertura seria preciso chegar mais perto da linha, então nunca sai para o outro lado. Se o
// lugar inteiro é mais estreito que o vão, veda com o maior raio que cabe nele.
class SealedStartFinder {
public:
    SealedStartFinder(const FillBounds& bounds, BucketFillCursor& cursor, int32_t radius)
        : bounds_(bounds), cursor_(cursor), radius_(radius) {}

    [[nodiscard]] SealedStart Find(int32_t x, int32_t y) {
        int32_t clearance = Clearance(x, y);
        // Cada volta sobe a folga; num trecho de folga igual, procura a subida em volta (até o teto).
        while (clearance <= radius_ * radius_) {
            std::vector<std::pair<int32_t, int32_t>> plateau{{x, y}};
            std::set<std::pair<int32_t, int32_t>> seen{{x, y}};
            bool climbed = false;
            for (size_t i = 0; i < plateau.size() && i < kMaxPlateau && !climbed; ++i) {
                climbed = Climb(plateau, seen, plateau[i], clearance, x, y);
            }
            if (!climbed) {
                break;
            }
        }
        int32_t radius = radius_;
        while (radius > 0 && clearance <= radius * radius) {
            --radius;
        }
        return {x, y, radius};
    }

private:
    static constexpr size_t kMaxPlateau = 4096;

    [[nodiscard]] bool Inside(int32_t x, int32_t y) const noexcept {
        return x >= bounds_.min_x && x <= bounds_.max_x && y >= bounds_.min_y && y <= bounds_.max_y;
    }

    // Distância² até o pixel não pintável mais próximo; acima de radius², não precisa saber quanto.
    [[nodiscard]] int32_t Clearance(int32_t x, int32_t y) {
        int32_t best = radius_ * radius_ + 1;
        for (int32_t dy = -radius_; dy <= radius_; ++dy) {
            for (int32_t dx = -radius_; dx <= radius_; ++dx) {
                const int32_t distance = dx * dx + dy * dy;
                if (distance < best && Inside(x + dx, y + dy) && !cursor_.CanFill(x + dx, y + dy)) {
                    best = distance;
                }
            }
        }
        return best;
    }

    // Um pixel do trecho: sobe para um vizinho com mais folga (true) ou acrescenta os de folga igual.
    bool Climb(std::vector<std::pair<int32_t, int32_t>>& plateau, std::set<std::pair<int32_t, int32_t>>& seen,
               std::pair<int32_t, int32_t> from, int32_t& clearance, int32_t& x, int32_t& y) {
        for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const std::pair<int32_t, int32_t> to{from.first + dx, from.second + dy};
            if (!Inside(to.first, to.second) || !cursor_.CanFill(to.first, to.second) || !seen.insert(to).second) {
                continue;
            }
            const int32_t there = Clearance(to.first, to.second);
            if (there > clearance) {
                clearance = there;
                std::tie(x, y) = to;
                return true;
            }
            if (there == clearance) {
                plateau.push_back(to);
            }
        }
        return false;
    }

    const FillBounds& bounds_;
    BucketFillCursor& cursor_;
    int32_t radius_;
};

// Clique num lugar mais estreito que o vão (uma mecha, a própria linha): os pedaços vedados do lugar são
// muitos e pequenos, e não são vizinhos a respeitar. Só contam as áreas onde o vão inteiro cabe.
FillMask WideNeighbors(const FillBounds& bounds, const BucketFillCursor& sealed_cursor, const FillMask& fillable,
                       int32_t full_radius) {
    FillMask wide(bounds.min_x, bounds.min_y, bounds.width, bounds.max_y - bounds.min_y + 1);
    BucketFillCursor cursor = sealed_cursor.WithMask(wide);
    const FillMask seeds = SealGaps(fillable, full_radius);
    for (int32_t y = bounds.min_y; y <= bounds.max_y; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = bounds.min_x; seeds.NextRun(y, x, bounds.max_x + 1, run_x0, run_x1); x = run_x1 + 1) {
            if (!wide.Get(run_x0, y)) {   // o trecho é contínuo: um pixel dele basta
                Flood(bounds, cursor, run_x0, y);
            }
        }
    }
    return wide;
}

// F23d — fechar vãos: vedar (encolher o pintável pela metade do vão: toda abertura menor fecha),
// detectar na área vedada e devolver a região até a linha. Marca o resultado em `mask`. false = o
// clique caiu num lugar estreito demais para vedar (usar o flood normal).
bool DetectClosingGaps(const FillBounds& bounds, BucketFillCursor& cursor, FillMask& mask, int32_t gap_px,
                       int32_t start_x, int32_t start_y) {
    const int32_t full_radius = (gap_px + 1) / 2;
    const SealedStart start = SealedStartFinder(bounds, cursor, full_radius).Find(start_x, start_y);
    if (start.radius <= 0) {
        return false;
    }
    const FillMask fillable = BuildFillableMask(bounds, cursor);
    FillMask sealed = SealGaps(fillable, start.radius);
    cursor.RestrictTo(&sealed);
    Flood(bounds, cursor, start.x, start.y);
    int32_t reach = start.radius * kReclaimReachPerRadius;
    if (start.radius < full_radius) {
        FillMask kept = WideNeighbors(bounds, cursor, fillable, full_radius);
        kept.UnionWith(mask);
        sealed = std::move(kept);
        reach = kReclaimWholeArea;
    }
    cursor.RestrictTo(nullptr);
    mask = ReclaimToLine(mask, sealed, fillable, reach);
    return true;
}

} // namespace

FillBounds ComputeFillBounds(const Canvas& canvas, const Selection& sel) noexcept {
    FillBounds b;
    b.min_x = 0;
    b.max_x = canvas.Width() - 1;
    b.min_y = 0;
    b.max_y = canvas.Height() - 1;

    if (sel.HasSelection()) {
        const RectI& sb = sel.Bounds();
        b.min_x = std::max(0, sb.x0);
        b.max_x = std::min(canvas.Width() - 1, sb.x1);
        b.min_y = std::max(0, sb.y0);
        b.max_y = std::min(canvas.Height() - 1, sb.y1);
    }

    b.width = b.max_x - b.min_x + 1;
    return b;
}

std::optional<FillMask> DetectConnected(BucketDetectionSource& source, const Selection& sel,
                                        const FillBounds& bounds, const BucketSettings& opts, int32_t start_x,
                                        int32_t start_y, std::optional<Color32> fill_color) {
    const Color32 target = source.Pixel(start_x, start_y);
    // Com outra origem, a cor vista pode vir de outra camada e a ativa ainda estar vazia.
    const bool own_layer = (source.Effective() == BucketSource::CurrentLayer);
    if (own_layer && fill_color && target == *fill_color && opts.expand_px <= 0) {
        return std::nullopt;
    }

    FillMask mask(bounds.min_x, bounds.min_y, bounds.width, bounds.max_y - bounds.min_y + 1);
    BucketFillCursor cursor(source, sel, mask, target, opts.tolerance);
    if (opts.gap_close_px > 0 && DetectClosingGaps(bounds, cursor, mask, opts.gap_close_px, start_x, start_y)) {
        return mask;
    }
    Flood(bounds, cursor, start_x, start_y);
    return mask;
}

FillMask CollectSealedRegions(BucketDetectionSource& source, const Selection& sel, const FillBounds& bounds,
                              const BucketSettings& opts, Color32 target, const FillMask& seeds,
                              const SealedRegionFn& accept) {
    const int32_t height = bounds.max_y - bounds.min_y + 1;
    FillMask scratch(bounds.min_x, bounds.min_y, bounds.width, height);
    BucketFillCursor probe(source, sel, scratch, target, opts.tolerance);
    const FillMask fillable = BuildFillableMask(bounds, probe);
    const int32_t radius = (opts.gap_close_px + 1) / 2;
    const FillMask sealed = SealGaps(fillable, radius);
    FillMask visited(bounds.min_x, bounds.min_y, bounds.width, height);
    FillMask accepted(bounds.min_x, bounds.min_y, bounds.width, height);
    const RectI& box = seeds.SetBounds();
    for (int32_t y = box.y0; y < box.y1; ++y) {
        int32_t run_x0 = 0;
        int32_t run_x1 = 0;
        for (int32_t x = box.x0; seeds.NextRun(y, x, box.x1, run_x0, run_x1); x = run_x1 + 1) {
            for (int32_t sx = run_x0; sx <= run_x1; ++sx) {
                if (!sealed.Get(sx, y) || visited.Get(sx, y)) {
                    continue;
                }
                FillMask region(bounds.min_x, bounds.min_y, bounds.width, height);
                BucketFillCursor cursor(source, sel, region, target, opts.tolerance);
                cursor.RestrictTo(&sealed);
                Flood(bounds, cursor, sx, y);
                visited.UnionWith(region);
                if (accept(region)) {
                    accepted.UnionWith(region);
                }
            }
        }
    }
    return ReclaimToLine(accepted, sealed, fillable, radius * kReclaimReachPerRadius);
}

} // namespace Draw
