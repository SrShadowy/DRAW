// F14/C0 — Medidor de determinismo entre plataformas (Linux x Windows, compiladores, -march).
//
// Le os .stroke VERSIONADOS em Program/tests/golden (bits identicos em qualquer maquina; gerar os
// pontos com sin/cos aqui contaminaria a entrada) e imprime um hash FNV-1a 64 dos PIXELS CRUS de
// cada camada. Hash de PNG nao serve: a compressao varia com a versao de zlib/Qt.
//
// Uso:
//   coop_determinism_probe [--golden DIR] [--dump DIR] [--compare DIR]
//     --dump DIR     grava <modo>_r<N>.rgba (largura, altura, RGBA cru) para comparar depois
//     --compare DIR  compara com dumps de OUTRA maquina: pixels divergentes e maior diferenca
//
// Alem dos 8 modos canonicos, roda uma sessao de ESTRESSE (muitos tracos de todos os modos uns
// sobre os outros, como numa pintura real). A entrada e gerada so com aritmetica INTEIRA (LCG),
// para ter bits identicos em qualquer plataforma.
//
// Nao e um teste do CTest: nao existe resposta "certa", a saida e uma medicao a ser registrada.

#include "../../src/brush/brush_engine.hpp"
#include "../../src/brush/stroke_session.hpp"
#include "../../src/core/canvas/canvas.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#if defined(_OPENMP)
#include <omp.h>
#endif

using namespace Draw;

namespace {

constexpr uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
// Repetir o ultimo traco amplifica divergencias de ultimo bit (Smudge/WaterColor realimentam).
constexpr int kRepeatCounts[] = {1, 10};

struct ModeEntry {
    const char* name;
};

constexpr ModeEntry kModes[] = {
    {"color"}, {"brush"}, {"watercolor"}, {"marker"},
    {"binary"}, {"eraser"}, {"blur"}, {"smudge"},
};

constexpr uint32_t kStressWidth = 800;
constexpr uint32_t kStressHeight = 600;
constexpr int kStressStrokes = 200;
constexpr int kStressPointsPerStroke = 40;
constexpr uint32_t kStressSeed = 20261201u;
constexpr double kSubpixelSteps = 256.0;   // fracoes exatas em binario (k/256)

constexpr BrushPaintMode kStressModes[] = {
    BrushPaintMode::Color, BrushPaintMode::Brush, BrushPaintMode::WaterColor,
    BrushPaintMode::Marker, BrushPaintMode::Smudge, BrushPaintMode::Blur,
    BrushPaintMode::Eraser, BrushPaintMode::Smudge,
};

struct Lcg {
    uint32_t state;
    uint32_t Next() noexcept {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    }
    // Valor exato em binario: inteiro + k/256. Chamadas SEQUENCIADAS: a ordem de avaliacao de
    // operandos/argumentos nao e definida em C++ e difere entre gcc e clang.
    double Coord(uint32_t range) noexcept {
        const uint32_t whole = Next() % range;
        const uint32_t frac = Next() % 256u;
        return static_cast<double>(whole) + static_cast<double>(frac) / kSubpixelSteps;
    }
    double Unit() noexcept { return static_cast<double>(Next() % 257u) / kSubpixelSteps; }
};

StrokeSession MakeStressSession() {
    StrokeSession session;
    session.canvas_width = kStressWidth;
    session.canvas_height = kStressHeight;
    Lcg rng{kStressSeed};
    for (int s = 0; s < kStressStrokes; ++s) {
        RecordedStroke stroke;
        stroke.params.mode = kStressModes[static_cast<size_t>(s) % std::size(kStressModes)];
        stroke.params.size = 6.0 + static_cast<double>(rng.Next() % 90u);
        stroke.params.density = 0.25 + 0.75 * rng.Unit();
        stroke.params.hardness = rng.Unit();
        stroke.params.color_blending = rng.Unit();
        stroke.params.dilution = 0.5 * rng.Unit();
        stroke.params.persistence = rng.Unit();
        stroke.params.spacing = 0.05;
        stroke.params.stabilizer = (s % 3 == 0) ? StabilizerLevel::L5 : StabilizerLevel::Off;
        const auto red = static_cast<uint8_t>(rng.Next());
        const auto green = static_cast<uint8_t>(rng.Next());
        const auto blue = static_cast<uint8_t>(rng.Next());
        stroke.color = Color32(red, green, blue, 255);
        stroke.target_layer_id = 1;
        double x = rng.Coord(kStressWidth);
        double y = rng.Coord(kStressHeight);
        for (int i = 0; i < kStressPointsPerStroke; ++i) {
            const double step_x = rng.Coord(41);
            const double step_y = rng.Coord(41);
            const double pressure = 0.1 + 0.9 * rng.Unit();
            x = std::clamp(x + step_x - 20.0, 0.0, static_cast<double>(kStressWidth - 1));
            y = std::clamp(y + step_y - 20.0, 0.0, static_cast<double>(kStressHeight - 1));
            stroke.points.emplace_back(Vec2(x, y), pressure, 0.0, 0.0, i * 16.0);
        }
        session.strokes.push_back(std::move(stroke));
    }
    return session;
}

struct Raster {
    int32_t width = 0;
    int32_t height = 0;
    std::vector<uint8_t> rgba;   // todas as camadas, em ordem, concatenadas
};

uint64_t Fnv1a(const std::vector<uint8_t>& bytes) {
    uint64_t h = kFnvOffset;
    for (uint8_t b : bytes) {
        h ^= b;
        h *= kFnvPrime;
    }
    return h;
}

Raster Capture(const Canvas& canvas) {
    Raster r;
    r.width = static_cast<int32_t>(canvas.Width());
    r.height = static_cast<int32_t>(canvas.Height());
    for (size_t i = 0; i < canvas.LayerCount(); ++i) {
        const Layer* layer = canvas.GetLayer(i);
        for (int32_t y = 0; y < r.height; ++y) {
            for (int32_t x = 0; x < r.width; ++x) {
                const Color32 c = layer->Grid().GetPixel(x, y);
                r.rgba.insert(r.rgba.end(), {c.r, c.g, c.b, c.a});
            }
        }
    }
    return r;
}

bool Replay(const StrokeSession& session, Raster& out) {
    Canvas canvas(session.canvas_width, session.canvas_height);
    BrushEngine engine;
    if (!ReplayStrokeSession(session, canvas, engine)) {
        return false;
    }
    out = Capture(canvas);
    return true;
}

bool Run(const std::string& stroke_path, int repeat, Raster& out) {
    StrokeSession session;
    if (!LoadStrokeSession(stroke_path, session) || session.strokes.empty()) {
        return false;
    }
    const RecordedStroke last = session.strokes.back();
    for (int i = 1; i < repeat; ++i) {
        session.strokes.push_back(last);
    }
    return Replay(session, out);
}

bool WriteDump(const std::string& path, const Raster& r) {
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        return false;
    }
    f.write(reinterpret_cast<const char*>(&r.width), sizeof(r.width));
    f.write(reinterpret_cast<const char*>(&r.height), sizeof(r.height));
    f.write(reinterpret_cast<const char*>(r.rgba.data()), static_cast<std::streamsize>(r.rgba.size()));
    return static_cast<bool>(f);
}

bool ReadDump(const std::string& path, Raster& r) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        return false;
    }
    const std::streamoff total = f.tellg();
    const std::streamoff header = sizeof(r.width) + sizeof(r.height);
    if (total < header) {
        return false;
    }
    f.seekg(0);
    f.read(reinterpret_cast<char*>(&r.width), sizeof(r.width));
    f.read(reinterpret_cast<char*>(&r.height), sizeof(r.height));
    r.rgba.resize(static_cast<size_t>(total - header));
    f.read(reinterpret_cast<char*>(r.rgba.data()), static_cast<std::streamsize>(r.rgba.size()));
    return static_cast<bool>(f);
}

void PrintPlatform() {
#if defined(_MSC_VER)
    std::printf("compilador : MSVC %d\n", _MSC_VER);
#elif defined(__clang__)
    std::printf("compilador : clang %s\n", __clang_version__);
#elif defined(__GNUC__)
    std::printf("compilador : gcc %s\n", __VERSION__);
#endif
#if defined(_WIN32)
    std::printf("sistema    : Windows\n");
#elif defined(__linux__)
    std::printf("sistema    : Linux\n");
#endif
#if defined(__FMA__)
    std::printf("FMA        : sim (contracao a*b+c pode mudar o ultimo bit)\n");
#else
    std::printf("FMA        : nao\n");
#endif
#if defined(__AVX2__)
    std::printf("AVX2       : sim\n");
#else
    std::printf("AVX2       : nao\n");
#endif
    std::printf("FLT_EVAL   : %d\n", static_cast<int>(FLT_EVAL_METHOD));
#if defined(_OPENMP)
    std::printf("OpenMP     : %d threads\n", omp_get_max_threads());
#else
    std::printf("OpenMP     : desligado\n");
#endif
}

void Report(const char* name, int repeat, const Raster& raster,
            const std::string& dump_dir, const std::string& compare_dir);

void Compare(const Raster& mine, const Raster& other, int& diff_pixels, int& max_delta) {
    diff_pixels = 0;
    max_delta = 0;
    if (mine.rgba.size() != other.rgba.size()) {
        diff_pixels = -1;
        return;
    }
    for (size_t i = 0; i < mine.rgba.size(); i += 4) {
        int delta = 0;
        for (size_t c = 0; c < 4; ++c) {
            delta = std::max(delta, std::abs(static_cast<int>(mine.rgba[i + c]) -
                                             static_cast<int>(other.rgba[i + c])));
        }
        if (delta > 0) {
            ++diff_pixels;
            max_delta = std::max(max_delta, delta);
        }
    }
}

void Report(const char* name, int repeat, const Raster& raster,
            const std::string& dump_dir, const std::string& compare_dir) {
    const std::string dump_name = std::string(name) + "_r" + std::to_string(repeat) + ".rgba";
    std::printf("%-11s %-4d %016llx", name, repeat, static_cast<unsigned long long>(Fnv1a(raster.rgba)));
    if (!dump_dir.empty() && !WriteDump(dump_dir + "/" + dump_name, raster)) {
        std::printf("  (falha ao gravar dump)");
    }
    if (!compare_dir.empty()) {
        Raster other;
        if (!ReadDump(compare_dir + "/" + dump_name, other)) {
            std::printf(" %-12s", "sem dump");
        } else {
            int diff_pixels = 0;
            int max_delta = 0;
            Compare(raster, other, diff_pixels, max_delta);
            std::printf(" %-12d %d", diff_pixels, max_delta);
        }
    }
    std::printf("\n");
}

} // namespace

int main(int argc, char* argv[]) {
#if defined(DRAW_TEST_GOLDEN_DIR)
    std::string golden_dir = DRAW_TEST_GOLDEN_DIR;
#else
    std::string golden_dir = "Program/tests/golden";
#endif
    std::string dump_dir;
    std::string compare_dir;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string flag = argv[i];
        if (flag == "--golden") {
            golden_dir = argv[i + 1];
        } else if (flag == "--dump") {
            dump_dir = argv[i + 1];
        } else if (flag == "--compare") {
            compare_dir = argv[i + 1];
        }
    }

    std::printf("=== F14/C0: determinismo do motor entre plataformas ===\n");
    PrintPlatform();
    std::printf("golden     : %s\n\n", golden_dir.c_str());
    std::printf("%-11s %-4s %-18s", "modo", "rep", "hash_pixels");
    if (!compare_dir.empty()) {
        std::printf(" %-12s %s", "px_diverg", "maior_delta");
    }
    std::printf("\n");

    int failures = 0;
    for (const ModeEntry& mode : kModes) {
        for (int repeat : kRepeatCounts) {
            Raster raster;
            const std::string stroke_path = golden_dir + "/" + mode.name + ".stroke";
            if (!Run(stroke_path, repeat, raster)) {
                std::printf("%-11s %-4d ERRO ao carregar %s\n", mode.name, repeat, stroke_path.c_str());
                ++failures;
                continue;
            }
            Report(mode.name, repeat, raster, dump_dir, compare_dir);
        }
    }

    Raster stress;
    if (Replay(MakeStressSession(), stress)) {
        Report("stress", kStressStrokes, stress, dump_dir, compare_dir);
    } else {
        std::printf("stress      ERRO no replay\n");
        ++failures;
    }
    return failures == 0 ? 0 : 1;
}
