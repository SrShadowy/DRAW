// Draw Coop — sonda do peso de um commit na rede. NAO e teste do CTest: imprime quantos bytes vão
// para CADA participante quando um gesto termina, com o ladrilho inteiro (zlib nível 1, o formato
// até o protocolo 8 e o de hoje para tudo que não é traço), com zlib mais forte (candidato, não
// usado) e com o commit de traço do protocolo 9 (`EncodeCommitPixels`: só a diferença para o
// ladrilho que o participante já tem, quando compensa). As duas colunas em uso chamam o código
// de verdade da sala.
//
//   coop_commit_size_probe
//
// Cenários: caneta fina numa camada vazia (lineart), a mesma caneta sobre pintura, pincel grande
// sobre pintura, e uma imagem colada (pintura inteira nova em 24 ladrilhos).

#include "brush/brush_engine.hpp"
#include "core/canvas/canvas.hpp"
#include "core/tiles/sparse_grid.hpp"
#include "net/coop_tiles.hpp"

#include <zlib.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

using namespace Draw;
using namespace Draw::Coop;

namespace {

constexpr int kCanvasSize = 2048;
constexpr int kStrongLevel = 6;
constexpr int kBackgroundStrokes = 260;
constexpr int kStrokePoints = 60;
constexpr uint32_t kLcgMul = 1664525u;
constexpr uint32_t kLcgAdd = 1013904223u;
constexpr int kPasteX0 = 256;
constexpr int kPasteY0 = 256;
constexpr int kPasteWidth = 1536;
constexpr int kPasteHeight = 1024;

using Snapshot = std::unordered_map<uint64_t, Tile>;

uint32_t Next(uint32_t& state) {
    state = state * kLcgMul + kLcgAdd;
    return state >> 8;
}

std::vector<uint8_t> TileBytes(const Tile* tile) {
    std::vector<uint8_t> bytes(Tile::BYTE_SIZE, 0);
    if (tile) {
        const auto* data = reinterpret_cast<const uint8_t*>(tile->Data());
        bytes.assign(data, data + Tile::BYTE_SIZE);
    }
    return bytes;
}

size_t Deflated(const std::vector<uint8_t>& raw, int level) {
    uLongf len = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> out(len);
    compress2(out.data(), &len, raw.data(), static_cast<uLong>(raw.size()), level);
    return len;
}

Snapshot Take(const Layer& layer) {
    Snapshot snap;
    for (const auto& [key, tile] : layer.Grid().Tiles()) {
        snap[key] = *tile;
    }
    return snap;
}

void Stroke(Canvas& canvas, const BrushParams& params, Color32 color, Vec2 from, Vec2 to) {
    BrushEngine engine;
    engine.SetParams(params);
    engine.SetActiveColor(color);
    engine.SetStabilizerLevel(0);
    engine.SetTargetLayerId(canvas.GetLayer(0)->Id());
    engine.BeginStroke(canvas, StrokePoint(from, 0.8));
    for (int i = 1; i < kStrokePoints; ++i) {
        const double t = static_cast<double>(i) / (kStrokePoints - 1);
        engine.UpdateStroke(canvas, StrokePoint(from + (to - from) * t, 0.5 + 0.4 * t));
    }
    engine.EndStroke(canvas);
}

BrushParams Pen() {
    BrushParams p;
    p.size = 12;
    p.hardness = 0.8;
    p.spacing = 0.1;
    return p;
}

BrushParams BigSoft() {
    BrushParams p;
    p.mode = BrushPaintMode::Brush;
    p.size = 180;
    p.hardness = 0.2;
    p.density = 0.6;
    p.color_blending = 0.4;
    p.spacing = 0.1;
    return p;
}

// Pintura de fundo: pinceladas macias de cores variadas, sempre as mesmas.
void PaintBackground(Canvas& canvas) {
    uint32_t state = 7;
    for (int i = 0; i < kBackgroundStrokes; ++i) {
        const Vec2 from(Next(state) % kCanvasSize, Next(state) % kCanvasSize);
        const Vec2 to(Next(state) % kCanvasSize, Next(state) % kCanvasSize);
        const Color32 color(static_cast<uint8_t>(Next(state)), static_cast<uint8_t>(Next(state)),
                            static_cast<uint8_t>(Next(state)), 255);
        Stroke(canvas, BigSoft(), color, from, to);
    }
}

// Compara a camada com o retrato de antes e soma o peso de cada ladrilho que mudou.
void Report(const char* name, const Layer& layer, const Snapshot& before) {
    size_t tiles = 0;
    size_t whole = 0;
    size_t strong = 0;
    size_t stroke_commit = 0;
    size_t as_diff = 0;
    double whole_ms = 0;
    double commit_ms = 0;
    for (const auto& [key, tile] : layer.Grid().Tiles()) {
        const auto it = before.find(key);
        const Tile* was = it != before.end() ? &it->second : nullptr;
        if (was && TileCrc32(*was) == TileCrc32(*tile)) {
            continue;
        }
        ++tiles;
        TileEncoding encoding = TileEncoding::Empty;
        Bytes data;
        auto t0 = std::chrono::steady_clock::now();
        EncodeTilePayload(tile.get(), encoding, data);
        auto t1 = std::chrono::steady_clock::now();
        whole_ms += std::chrono::duration<double, std::milli>(t1 - t0).count();
        whole += data.size();
        strong += Deflated(TileBytes(tile.get()), kStrongLevel);
        CommitTileMsg msg;
        t0 = std::chrono::steady_clock::now();
        EncodeCommitPixels(tile.get(), was, msg);
        t1 = std::chrono::steady_clock::now();
        commit_ms += std::chrono::duration<double, std::milli>(t1 - t0).count();
        stroke_commit += msg.data.size();
        as_diff += msg.encoding == TileEncoding::ZlibXor ? 1 : 0;
    }
    std::printf("%-30s %3zu ladrilhos | inteiro %8zu B (%6.2f ms) | zlib 6 %8zu B | commit de traco %8zu B "
                "(%6.2f ms, %zu como diferenca)\n",
                name, tiles, whole, whole_ms, strong, stroke_commit, commit_ms, as_diff);
}

} // namespace

int main(int argc, char** argv) {
    const bool smoke = argc > 1 && std::strcmp(argv[1], "--smoke") == 0;
    std::printf("Peso de um commit por participante (ladrilho de %d px, %zu bytes sem compactar)\n",
                Tile::SIZE, static_cast<size_t>(Tile::BYTE_SIZE));

    Canvas blank(kCanvasSize, kCanvasSize, 300.0);
    Snapshot before = Take(*blank.GetLayer(0));
    Stroke(blank, Pen(), Color32(20, 20, 20, 255), Vec2(300, 300), Vec2(1100, 800));
    Report("caneta 12 px, camada vazia", *blank.GetLayer(0), before);
    if (smoke) {
        return 0;
    }

    Canvas painted(kCanvasSize, kCanvasSize, 300.0);
    PaintBackground(painted);
    const Snapshot empty;
    Report("pintura nova na folha toda", *painted.GetLayer(0), empty);

    before = Take(*painted.GetLayer(0));
    Stroke(painted, Pen(), Color32(20, 20, 20, 255), Vec2(300, 300), Vec2(1100, 800));
    Report("caneta 12 px sobre pintura", *painted.GetLayer(0), before);

    before = Take(*painted.GetLayer(0));
    Stroke(painted, BigSoft(), Color32(230, 80, 40, 255), Vec2(200, 1500), Vec2(1700, 600));
    Report("pincel 180 px sobre pintura", *painted.GetLayer(0), before);
    return 0;
}
