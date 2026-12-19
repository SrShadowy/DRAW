#include "cli/app_cli_runner.hpp"
#include "brush/brush_engine.hpp"
#include "brush/stroke_session.hpp"
#include "core/canvas/canvas.hpp"
#include "core/base/logger.hpp"
#include "io/draw_io.hpp"
#include "io/image_exporter.hpp"
#include "render/bench_runner.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace Draw {

namespace {

int RunProfileCommand() {
    std::printf("========================================================================\n");
    std::printf(" DRAW Profiling Helper\n");
    std::printf("========================================================================\n");
    std::printf("Para capturar stack traces com call-graph usando Linux perf:\n");
    std::printf("  perf record -F 999 -g -- ./build/Desktop_Debug/DRAW --bench large\n");
    std::printf("  perf report -g 'graph,0.5,caller'\n");
    std::printf("========================================================================\n");
    std::printf("Iniciando cenário de estresse 'large'...\n");
    return BenchRunner::Run("large");
}

int RunReplayCommand(const CliOptions& opts) {
    LOG_INFO("Replay", "Iniciando modo headless replay: {} (repetições: {})",
             opts.replay_path, opts.repeat_count);
    StrokeSession session;
    if (!LoadStrokeSession(opts.replay_path, session)) {
        LOG_ERROR("Replay", "Falha crítica ao ler arquivo de replay: {}", opts.replay_path);
        return 1;
    }

    Canvas canvas(session.canvas_width, session.canvas_height);
    BrushEngine engine;

    for (int r = 0; r < opts.repeat_count; ++r) {
        if (r > 0) {
            canvas.ClearLayers();
            canvas.AddLayer("Camada 1", LayerType::Raster);
        }
        ReplayStrokeSession(session, canvas, engine);
    }

    if (!opts.out_path.empty()) {
        if (opts.out_path.ends_with(".draw")) {
            DrawIO::Save(opts.out_path, canvas);
        } else {
            ImageExporter::Export(opts.out_path, canvas, true);
        }
        LOG_INFO("Replay", "Replay finalizado com sucesso. Arquivo exportado: {}", opts.out_path);
    } else {
        LOG_INFO("Replay", "Replay finalizado com sucesso sem arquivo de saída.");
    }

    return 0;
}

} // namespace

CliOptions ParseCliOptions(int argc, char* argv[]) {
    CliOptions opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--record" && i + 1 < argc) {
            opts.record_path = argv[++i];
        } else if (arg == "--replay" && i + 1 < argc) {
            opts.replay_path = argv[++i];
        } else if (arg == "--bench" && i + 1 < argc) {
            opts.bench_scenario = argv[++i];
        } else if (arg == "--dump-canvas" && i + 1 < argc) {
            opts.dump_canvas_path = argv[++i];
        } else if (arg == "--profile") {
            opts.run_profile = true;
        } else if (arg == "--out" && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (arg == "--repeat" && i + 1 < argc) {
            opts.repeat_count = std::max(1, std::atoi(argv[++i]));
        } else if (!arg.starts_with("-")) {
            opts.open_doc_path = arg;
        }
    }
    return opts;
}

bool TryRunHeadlessCli(const CliOptions& opts, int& out_exit_code) {
    if (opts.run_profile) {
        out_exit_code = RunProfileCommand();
        return true;
    }
    if (!opts.bench_scenario.empty()) {
        out_exit_code = BenchRunner::Run(opts.bench_scenario, opts.dump_canvas_path);
        return true;
    }
    if (!opts.replay_path.empty()) {
        out_exit_code = RunReplayCommand(opts);
        return true;
    }
    return false;
}

} // namespace Draw
