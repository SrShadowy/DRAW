#pragma once

#include "stroke_point.hpp"
#include "brush_params.hpp"
#include "../core/canvas/canvas.hpp"
#include <vector>
#include <string>
#include <cstdint>

namespace Draw {

class BrushEngine;

// Traço individual registrado com parâmetros completos e lista de pontos
struct RecordedStroke {
    BrushParams params;
    Color32 color{0, 0, 0, 255};
    int32_t target_layer_id = -1;
    std::vector<StrokePoint> points;
};

// Sessão completa gravada contendo dimensões do canvas e sequência de traços
struct StrokeSession {
    uint32_t canvas_width = 800;
    uint32_t canvas_height = 600;
    Color32 paper_color{255, 255, 255, 255};
    std::vector<RecordedStroke> strokes;
};

// Salva sessão em formato binário versionado DRAWSTRK
bool SaveStrokeSession(const std::string& filepath, const StrokeSession& session);

// Carrega sessão do arquivo binário
bool LoadStrokeSession(const std::string& filepath, StrokeSession& session);

// Executa replay headless determinístico no canvas usando o motor de pincel
bool ReplayStrokeSession(const StrokeSession& session, Canvas& canvas, BrushEngine& engine);

} // namespace Draw
