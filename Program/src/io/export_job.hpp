#pragma once

#include "layer_export.hpp"
#include "user_settings_export_io.hpp"
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace Draw {

// F42f — uma exportação inteira, decidida antes de começar: o que sai, em que tamanho e para onde.
// RunExportJob só lê o documento, então roda em segundo plano sobre um ShareCanvasSnapshot.
struct ExportJob {
    ExportSettings settings;
    int32_t width = 0;    // tamanho do arquivo; PSD e PSB saem sempre no tamanho do documento
    int32_t height = 0;
    double dpi = 0;       // gravado no arquivo; 0 = não grava
    std::string folder;
    std::string name;     // nome do arquivo, ou o começo do nome no camada por camada
    std::vector<LayerExportEntry> layers;   // só no camada por camada
};

// Lado maior de um arquivo exportado, em pixels.
inline constexpr int32_t kMaxExportSidePx = 30000;

// Conversa entre quem espera e a thread que exporta.
struct ExportControl {
    std::atomic<int> done{0};          // passos já tentados (ver ExportJobSteps)
    std::atomic<bool> cancel{false};   // vale antes do próximo arquivo e antes de gravar o atual
};

struct ExportOutcome {
    int written = 0;
    std::vector<std::string> failed;   // caminhos que não gravaram (os outros seguem)
    bool cancelled = false;
};

// Os arquivos que a exportação grava, na ordem (para mostrar e para perguntar antes de sobrescrever).
[[nodiscard]] std::vector<std::string> ExportJobPaths(const ExportJob& job);

// Quantos passos ela tem para mostrar o andamento: um por arquivo; no PDF, um por página.
[[nodiscard]] int ExportJobSteps(const ExportJob& job);

// Cada arquivo só aparece na pasta depois de inteiro: cancelar ou falhar não deixa pedaço nem estraga o
// que já existia com o mesmo nome.
[[nodiscard]] ExportOutcome RunExportJob(const Canvas& canvas, const ExportJob& job, ExportControl& control);

} // namespace Draw
