#include "liquify_warp.hpp"
#include "liquify_sampling.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

namespace Draw {

namespace {

// Redesenho pequeno não paga a divisão entre threads; acima disto os ladrilhos são repartidos, até
// o teto (o mesmo dos carimbos de mistura do pincel). Medição na F22 do ROADMAP.
constexpr int64_t kParallelMinPixels = 96 * 96;
constexpr int kMaxWarpThreads = 12;

constexpr int32_t kCellMask = kLiquifyCellPx - 1;
constexpr size_t kRowNodes = static_cast<size_t>(kLiquifyNodesPerTile) + 1;
using RowField = std::array<float, kRowNodes>;

// A seleção vista de dentro de um ladrilho.
struct SelectionGate {
    bool everything = true;      // sem seleção: todo pixel pode mudar
    bool by_mask = false;
    RectI local;                 // caixa da seleção em px locais do ladrilho
    const Tile* mask = nullptr;  // ladrilho da máscara (seleção por máscara)

    [[nodiscard]] bool Allows(int32_t x, int32_t y) const noexcept {
        if (everything) {
            return true;
        }
        if (!local.Contains(x, y)) {
            return false;
        }
        if (!by_mask) {
            return true;
        }
        return mask && mask->Data()[y * Tile::SIZE + x].a > 0;
    }
};

// O campo num ladrilho de pixels. É o mesmo para todas as grades redesenhadas ali.
struct TileField {
    LiquifyNodeBlock nodes;   // os nós de que o ladrilho depende
    Vec2 lowest;              // menor e maior deslocamento entre eles
    Vec2 highest;
    bool identity = true;     // campo todo zero aqui: a saída é o original
};

// Tudo o que o laço de pixels de um ladrilho precisa, já resolvido.
struct TileJob {
    int32_t px0 = 0;                 // canto do ladrilho em px de canvas
    int32_t py0 = 0;
    RectI local;                     // área a redesenhar, em px locais
    const Tile* original = nullptr;  // o ladrilho do original nesta posição
    const TileField* field = nullptr;
    LiquifySourceWindow window;
    SelectionGate gate;
    const LiquifyWarpOptions* options = nullptr;
    Tile* dest = nullptr;            // onde desenhar (WarpLiquifyAreas)
};

[[nodiscard]] SelectionGate MakeGate(const Selection* selection, int32_t tx, int32_t ty) noexcept {
    SelectionGate gate;
    if (!selection || !selection->HasSelection()) {
        return gate;
    }
    gate.everything = false;
    gate.by_mask = selection->Kind() == SelectionKind::Mask;
    const RectI& bounds = selection->Bounds();
    const int32_t px0 = tx * Tile::SIZE;
    const int32_t py0 = ty * Tile::SIZE;
    gate.local = RectI(bounds.x0 - px0, bounds.y0 - py0, bounds.x1 - px0, bounds.y1 - py0);
    if (gate.by_mask) {
        gate.mask = selection->MaskGrid().GetTile(tx, ty);
    }
    return gate;
}

// Menor e maior deslocamento entre os nós do ladrilho. false = todos zero.
[[nodiscard]] bool DisplacementRange(const LiquifyNodeBlock& nodes, Vec2& lowest, Vec2& highest) noexcept {
    const auto [min_x, max_x] = std::minmax_element(nodes.dx.begin(), nodes.dx.end());
    const auto [min_y, max_y] = std::minmax_element(nodes.dy.begin(), nodes.dy.end());
    lowest = Vec2(*min_x, *min_y);
    highest = Vec2(*max_x, *max_y);
    const bool moves_x = *min_x != kLiquifyNoShift || *max_x != kLiquifyNoShift;
    const bool moves_y = *min_y != kLiquifyNoShift || *max_y != kLiquifyNoShift;
    return moves_x || moves_y;
}

[[nodiscard]] TileField MakeTileField(const LiquifyField& field, int32_t tx, int32_t ty) {
    TileField tile_field;
    field.Gather(LiquifyNodesOfPixelTile(tx, ty), tile_field.nodes);
    tile_field.identity = !DisplacementRange(tile_field.nodes, tile_field.lowest, tile_field.highest);
    return tile_field;
}

[[nodiscard]] LiquifySourceWindow MakeWindow(const SparseGrid& source, const TileJob& job) {
    const Vec2 lowest = job.field->lowest;
    const Vec2 highest = job.field->highest;
    // Um pixel a mais para o vizinho da interpolação.
    const int32_t x0 = job.px0 + job.local.x0 + static_cast<int32_t>(std::floor(lowest.x));
    const int32_t y0 = job.py0 + job.local.y0 + static_cast<int32_t>(std::floor(lowest.y));
    const int32_t x1 = job.px0 + job.local.x1 + static_cast<int32_t>(std::ceil(highest.x));
    const int32_t y1 = job.py0 + job.local.y1 + static_cast<int32_t>(std::ceil(highest.y));

    LiquifySourceWindow window;
    window.tx0 = x0 >> Tile::COORD_SHIFT;
    window.ty0 = y0 >> Tile::COORD_SHIFT;
    window.cols = (x1 >> Tile::COORD_SHIFT) - window.tx0 + 1;
    window.rows = (y1 >> Tile::COORD_SHIFT) - window.ty0 + 1;
    window.tiles.reserve(static_cast<size_t>(window.cols) * static_cast<size_t>(window.rows));
    for (int32_t row = 0; row < window.rows; ++row) {
        for (int32_t col = 0; col < window.cols; ++col) {
            const Tile* tile = source.GetTile(window.tx0 + col, window.ty0 + row);
            window.any = window.any || tile != nullptr;
            window.tiles.push_back(tile);
        }
    }
    return window;
}

[[nodiscard]] TileJob MakeJob(const SparseGrid& source, const TileField& tile_field, int32_t tx, int32_t ty,
                              const RectI& local, const LiquifyWarpOptions& options) {
    TileJob job;
    job.px0 = tx * Tile::SIZE;
    job.py0 = ty * Tile::SIZE;
    job.local = local;
    job.original = source.GetTile(tx, ty);
    job.field = &tile_field;
    job.options = &options;
    if (!tile_field.identity) {
        job.window = MakeWindow(source, job);
        job.gate = MakeGate(options.selection, tx, ty);
    }
    return job;
}

// O campo ao longo da linha `y` do ladrilho, um valor por coluna de nós.
void RowDisplacement(const LiquifyNodeBlock& nodes, int32_t y, RowField& row_dx, RowField& row_dy) noexcept {
    const size_t top = static_cast<size_t>(y >> kLiquifyCellShift) * kRowNodes;
    const size_t bottom = top + kRowNodes;
    const float fy = static_cast<float>(y & kCellMask) / static_cast<float>(kLiquifyCellPx);
    for (size_t col = 0; col < kRowNodes; ++col) {
        row_dx[col] = nodes.dx[top + col] + (nodes.dx[bottom + col] - nodes.dx[top + col]) * fy;
        row_dy[col] = nodes.dy[top + col] + (nodes.dy[bottom + col] - nodes.dy[top + col]) * fy;
    }
}

// Copia a área do original para a saída (campo zero: nada se mexe).
void CopyOriginal(const TileJob& job, Color32* dest) noexcept {
    const size_t width = static_cast<size_t>(job.local.Width());
    for (int32_t y = job.local.y0; y < job.local.y1; ++y) {
        const size_t at = static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(job.local.x0);
        if (job.original) {
            std::memcpy(static_cast<void*>(dest + at), job.original->Data() + at, width * sizeof(Color32));
        } else {
            std::memset(static_cast<void*>(dest + at), 0, width * sizeof(Color32));
        }
    }
}

void WarpRows(const TileJob& job, Color32* dest) noexcept {
    const LiquifyWarpOptions& options = *job.options;
    const Color32* original = job.original ? job.original->Data() : nullptr;
    RowField row_dx;
    RowField row_dy;
    for (int32_t y = job.local.y0; y < job.local.y1; ++y) {
        RowDisplacement(job.field->nodes, y, row_dx, row_dy);
        for (int32_t x = job.local.x0; x < job.local.x1; ++x) {
            const size_t at = static_cast<size_t>(y) * Tile::SIZE + static_cast<size_t>(x);
            const Color32 kept = original ? original[at] : Color32::Transparent();
            const size_t col = static_cast<size_t>(x >> kLiquifyCellShift);
            const float fx = static_cast<float>(x & kCellMask) / static_cast<float>(kLiquifyCellPx);
            const float dx = row_dx[col] + (row_dx[col + 1] - row_dx[col]) * fx;
            const float dy = row_dy[col] + (row_dy[col + 1] - row_dy[col]) * fx;
            if ((dx == kLiquifyNoShift && dy == kLiquifyNoShift) || !job.gate.Allows(x, y)) {
                dest[at] = kept;
                continue;
            }
            const int32_t sx = LiquifySubpixelPosition(job.px0 + x, dx);
            const int32_t sy = LiquifySubpixelPosition(job.py0 + y, dy);
            const Color32 moved = (options.sampling == LiquifySampling::Nearest)
                ? LiquifySampleNearest(job.window, sx, sy)
                : LiquifySampleBilinear(job.window, sx, sy);
            dest[at] = options.lock_alpha ? LiquifyKeepAlpha(moved, kept) : moved;
        }
    }
}

void RenderJob(const TileJob& job, Color32* dest) noexcept {
    if (job.field->identity) {
        CopyOriginal(job, dest);
    } else {
        WarpRows(job, dest);
    }
}

// A parte de `area` que cai no ladrilho (tx, ty), em px locais.
[[nodiscard]] RectI LocalArea(const RectI& area, int32_t tx, int32_t ty) noexcept {
    const RectI tile(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE);
    const RectI inside = area.Intersected(tile);
    return RectI(inside.x0 - tile.x0, inside.y0 - tile.y0, inside.x1 - tile.x0, inside.y1 - tile.y0);
}

// Threads do redesenho, limitadas pela máquina. Conta todas: quem chama (a thread da
// interface) é uma das que trabalham.
[[nodiscard]] int WarpThreadCount() noexcept {
    static const int usable = []() {
        const unsigned int hardware = std::thread::hardware_concurrency();
        return (hardware > 1) ? static_cast<int>(hardware) : 1;
    }();
    return std::min(usable, kMaxWarpThreads);
}

// Os ladrilhos (tx0..tx1, ty0..ty1) vistos como uma grade contínua.
struct TileRange {
    int32_t tx0 = 0;
    int32_t ty0 = 0;
    int32_t tx1 = 0;
    int32_t ty1 = 0;

    [[nodiscard]] size_t Columns() const noexcept { return static_cast<size_t>(tx1 - tx0 + 1); }
    [[nodiscard]] size_t Count() const noexcept { return Columns() * static_cast<size_t>(ty1 - ty0 + 1); }
    [[nodiscard]] size_t Index(int32_t tx, int32_t ty) const noexcept {
        return static_cast<size_t>(ty - ty0) * Columns() + static_cast<size_t>(tx - tx0);
    }
};

[[nodiscard]] TileRange TilesOf(const RectI& area) noexcept {
    return TileRange{area.x0 >> Tile::COORD_SHIFT, area.y0 >> Tile::COORD_SHIFT,
                     (area.x1 - 1) >> Tile::COORD_SHIFT, (area.y1 - 1) >> Tile::COORD_SHIFT};
}

// Um trabalho por ladrilho de `pass` dentro de `area`, com o ladrilho de destino já criado. Onde
// não há o que desenhar nem o que apagar, não entra trabalho (nem ladrilho novo).
void AppendPassJobs(const LiquifyWarpPass& pass, const RectI& area, const TileRange& range,
                    const std::vector<TileField>& fields, std::vector<TileJob>& jobs, int64_t& pixels) {
    const RectI bounded = area.Intersected(pass.options.clip);
    if (bounded.IsEmpty() || !pass.source || !pass.dest) {
        return;
    }
    const TileRange own = TilesOf(bounded);
    for (int32_t ty = own.ty0; ty <= own.ty1; ++ty) {
        for (int32_t tx = own.tx0; tx <= own.tx1; ++tx) {
            const TileField& tile_field = fields[range.Index(tx, ty)];
            TileJob job = MakeJob(*pass.source, tile_field, tx, ty, LocalArea(bounded, tx, ty), pass.options);
            const bool has_dest = static_cast<const SparseGrid&>(*pass.dest).GetTile(tx, ty) != nullptr;
            const bool nothing_arrives = tile_field.identity ? (job.original == nullptr) : !job.window.any;
            if (!has_dest && !job.original && nothing_arrives) {
                continue;   // vazio antes e vazio depois: não cria ladrilho
            }
            job.dest = pass.dest->GetOrCreateTile(tx, ty);
            if (!job.dest) {
                continue;
            }
            pixels += int64_t{job.local.Width()} * job.local.Height();
            jobs.push_back(std::move(job));
        }
    }
}

} // namespace

void WarpLiquifyAreas(const LiquifyField& field, const RectI& area, std::span<const LiquifyWarpPass> passes) {
    if (area.IsEmpty() || passes.empty()) {
        return;
    }
    // O campo de cada ladrilho é lido uma vez e vale para todas as grades.
    const TileRange range = TilesOf(area);
    std::vector<TileField> fields;
    fields.reserve(range.Count());
    for (int32_t ty = range.ty0; ty <= range.ty1; ++ty) {
        for (int32_t tx = range.tx0; tx <= range.tx1; ++tx) {
            fields.push_back(MakeTileField(field, tx, ty));
        }
    }
    // Criar ladrilho mexe na grade: fica fora da parte dividida entre threads.
    std::vector<TileJob> jobs;
    int64_t pixels = 0;
    for (const LiquifyWarpPass& pass : passes) {
        AppendPassJobs(pass, area, range, fields, jobs, pixels);
    }

    // Cada trabalho escreve só no próprio ladrilho e cada pixel depende só do original e do campo:
    // o resultado é o mesmo com qualquer número de threads.
    const int total = static_cast<int>(jobs.size());
#if defined(_OPENMP)
    #pragma omp parallel for schedule(dynamic, 1) num_threads(WarpThreadCount()) \
        if(total > 1 && pixels >= kParallelMinPixels)
#endif
    for (int i = 0; i < total; ++i) {
        RenderJob(jobs[static_cast<size_t>(i)], jobs[static_cast<size_t>(i)].dest->Data());
        jobs[static_cast<size_t>(i)].dest->MarkDirty();
    }
}

void WarpLiquifyArea(const SparseGrid& source, const LiquifyField& field, const RectI& area,
                     const LiquifyWarpOptions& options, SparseGrid& dest) {
    const LiquifyWarpPass pass{&source, &dest, options};
    WarpLiquifyAreas(field, area, std::span<const LiquifyWarpPass>(&pass, 1));
}

bool WarpLiquifyTile(const SparseGrid& source, const LiquifyField& field, int32_t tx, int32_t ty,
                     const LiquifyWarpOptions& options, Tile& out) {
    const RectI whole(tx * Tile::SIZE, ty * Tile::SIZE, (tx + 1) * Tile::SIZE, (ty + 1) * Tile::SIZE);
    const Tile* original = source.GetTile(tx, ty);
    if (original) {
        out = *original;
    } else {
        out.Clear();
    }
    const RectI bounded = whole.Intersected(options.clip);
    if (!bounded.IsEmpty()) {
        const TileField tile_field = MakeTileField(field, tx, ty);
        if (!tile_field.identity) {
            WarpRows(MakeJob(source, tile_field, tx, ty, LocalArea(bounded, tx, ty), options), out.Data());
        }
    }
    out.MarkDirty();
    return !out.IsCompletelyTransparent();
}

} // namespace Draw
