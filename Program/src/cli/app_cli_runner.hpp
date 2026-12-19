#pragma once

#include <string>

namespace Draw {

/// Opções de linha de comando suportadas pelo binário principal.
struct CliOptions {
    std::string record_path;
    std::string replay_path;
    std::string bench_scenario;
    std::string dump_canvas_path;
    std::string out_path;
    std::string open_doc_path;
    int repeat_count = 1;
    bool run_profile = false;
};

/// Interpreta argv para preencher as opções headless e de documento inicial.
CliOptions ParseCliOptions(int argc, char* argv[]);

/// Executa modos headless (--profile, --bench, --replay) quando solicitados.
/// Retorna true se um modo headless foi executado e preenche out_exit_code.
bool TryRunHeadlessCli(const CliOptions& opts, int& out_exit_code);

} // namespace Draw
