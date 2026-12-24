// Sonda de medição do Mover (não é teste): tempo de apertar, arrastar e soltar e pico de memória
// com camadas cheias. Uso: move_bench_probe [camadas] [lado_px].
#include "../src/tools/move_tool.hpp"
#if !defined(_WIN32)
#include <sys/resource.h>
#endif
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace Draw;

namespace {

double Ms(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

long PeakRssMb() {   // 0 no Windows
#if defined(_WIN32)
    return 0;
#else
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    return usage.ru_maxrss / 1024;
#endif
}

uint64_t HashLayers(const Canvas& canvas) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        std::vector<uint64_t> keys;
        for (const auto& [key, tile] : canvas.GetLayer(i)->Grid().Tiles()) {
            keys.push_back(key);
        }
        std::sort(keys.begin(), keys.end());
        for (uint64_t key : keys) {
            const Tile* tile = canvas.GetLayer(i)->Grid().GetTile(SparseGrid::KeyToTileX(key), SparseGrid::KeyToTileY(key));
            h = (h ^ key) * 1099511628211ULL;
            for (size_t p = 0; p < Tile::PIXEL_COUNT; ++p) {
                const Color32 c = tile->Data()[p];
                h = (h ^ ((uint64_t(c.r) << 24) | (uint64_t(c.g) << 16) | (uint64_t(c.b) << 8) | c.a)) * 1099511628211ULL;
            }
        }
    }
    return h;
}

} // namespace

int main(int argc, char** argv) {
    const int layer_count = argc > 1 ? std::atoi(argv[1]) : 2;
    const int32_t side = argc > 2 ? std::atoi(argv[2]) : 4096;
    Canvas canvas(side, side, 300.0);
    std::vector<int> ids;
    for (int l = 0; l < layer_count; ++l) {
        Layer* layer = l == 0 ? canvas.GetLayer(0) : canvas.AddLayer("L").get();
        for (int32_t ty = 0; ty < side / Tile::SIZE; ++ty) {
            for (int32_t tx = 0; tx < side / Tile::SIZE; ++tx) {
                Tile* tile = layer->Grid().GetOrCreateTile(tx, ty);
                for (size_t i = 0; i < Tile::PIXEL_COUNT; ++i) {
                    tile->Data()[i] = Color32(uint8_t(i + tx), uint8_t(ty * 3 + l), uint8_t(i >> 8), 255);
                }
                tile->MarkDirty();
            }
        }
        ids.push_back(layer->Id());
    }
    const long rss_start = PeakRssMb();
    HistoryManager history(size_t(8) << 30, 100);
    MoveTool tool;
    std::vector<std::pair<int32_t, int32_t>> dirty;

    auto t = std::chrono::steady_clock::now();
    tool.MousePress(canvas, Vec2(100, 100), ids);
    const double press_ms = Ms(t);

    double free_ms = 1e9;
    for (int step = 1; step <= 5; ++step) {
        t = std::chrono::steady_clock::now();
        tool.MouseMove(canvas, Vec2(100 + step * 7, 100 + step * 3), dirty);
        free_ms = std::min(free_ms, Ms(t));
    }
    double aligned_ms = 1e9;
    for (int step = 1; step <= 3; ++step) {
        t = std::chrono::steady_clock::now();
        tool.MouseMove(canvas, Vec2(100 + step * 256, 100), dirty);
        aligned_ms = std::min(aligned_ms, Ms(t));
    }
    tool.MouseMove(canvas, Vec2(137, 121), dirty);
    t = std::chrono::steady_clock::now();
    tool.MouseRelease(canvas, history, dirty);
    const double release_ms = Ms(t);
    const uint64_t moved = HashLayers(canvas);

    t = std::chrono::steady_clock::now();
    history.Undo(canvas);
    const double undo_ms = Ms(t);
    const uint64_t undone = HashLayers(canvas);

    std::cout << "camadas=" << layer_count << " lado=" << side << " apertar_ms=" << press_ms
              << " mover_livre_ms=" << free_ms << " mover_256_ms=" << aligned_ms << " soltar_ms=" << release_ms
              << " desfazer_ms=" << undo_ms << " rss_inicio_mb=" << rss_start << " rss_pico_mb=" << PeakRssMb()
              << " hash_movido=" << moved << " hash_desfeito=" << undone << std::endl;

    // F36a: segurar a seta do Mover, a 30 repetições por segundo, durante 4 s.
    constexpr int kArrowTouches = 120;
    HistoryManager arrow_history;
    const auto arrow_start = std::chrono::steady_clock::now();
    for (int i = 0; i < kArrowTouches; ++i) {
        std::vector<std::pair<int32_t, int32_t>> arrow_dirty;
        MoveTool::Nudge(canvas, arrow_history, 1, 0, arrow_dirty, ids);
    }
    std::cout << "seta segurada: " << kArrowTouches << " toques, " << Ms(arrow_start) / kArrowTouches
              << " ms por toque, " << arrow_history.UndoSteps() << " passo(s) de desfazer, "
              << arrow_history.CurrentMemoryBytes() / (1024 * 1024) << " MB no historico" << std::endl;
    return 0;
}
