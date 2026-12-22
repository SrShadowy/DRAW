#pragma once

#include "dab_capabilities.hpp"
#include <cstdint>
#include <string>

namespace Draw {

class Canvas;
class DabAccelerator;
class Layer;
struct BrushParams;

// Quem pinta o traço que vai começar. É a resposta única usada pelo motor, pela pincelada em
// segundo plano e pelo HUD: Gpu = acelerador da placa; Worker = trabalhador em segundo plano
// (processador, outra thread); Cpu = motor do processador na janela.
enum class StrokePainter : uint8_t { Cpu, Gpu, Worker };

struct StrokeRouteRequest {
    const BrushParams& params;
    const Canvas& canvas;
    const Layer& layer;
    bool paints_mask = false;
    DabFeatures context = 0;              // simetria, sala (ver DabFeature)
    const DabAccelerator* accelerator = nullptr;
    // A tela aceita a pincelada em segundo plano para este traço (preferência, pincel de pigmento,
    // sem sala/máscara/guia)? A decisão final entre placa e trabalhador é desta função.
    bool worker_allowed = false;
};

struct StrokeRoute {
    StrokePainter painter = StrokePainter::Cpu;
    DabFeatures missing = 0;   // recursos que faltam ao acelerador (quando não vai pela placa)
    std::string reason;        // "" aceito; senão motivo curto para o HUD/log
};

// A única pergunta "quem pinta este traço e por quê". O acelerador é consultado por
// DabAccelerator::AssessStroke, que pode expressar combinações (ex.: modo Cor só com pigmento);
// `missing`/`reason` vêm daí. Se o acelerador recusa no meio do caminho, o traço fica no
// processador da janela (Cpu), não no trabalhador.
[[nodiscard]] StrokeRoute DecideStrokeRoute(const StrokeRouteRequest& request);

} // namespace Draw
