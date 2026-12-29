#pragma once

#include "../../brush/stroke_auto_shape.hpp"
#include "../../brush/stroke_point.hpp"
#include "../../core/tiles/tile.hpp"
#include <QTimer>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Draw {

class CanvasWidget;

// Aviso no overlay enquanto a caneta está parada no fim do traço: na metade do tempo, "Identificando
// forma…"; no tempo todo, a forma reconhecida ("solte para aplicar"); ao soltar, "Aplicado". O timer
// só MOSTRA o aviso: quem decide é o timestamp dos eventos (I8). Na mesa digitalizadora chegam eventos
// com a caneta parada; o timer só recomeça quando a caneta sai do raio de tremor.
struct AutoShapeHint {
    QTimer timer;
    Vec2 anchor{0, 0};
    int phase = 0;          // 0 = nada mostrado, 1 = identificando, 2 = forma (ou nenhuma) mostrada
    bool connected = false;
};

struct CanvasAutoShapeState {
    AutoShapeSettings settings;
    std::vector<StrokePoint> points;   // do traço em andamento
    AutoShapeHint hint;                // o aviso enquanto a caneta segura
};

// F26 — forma automática no canvas. O traço livre termina e entra no histórico (e no coop) como
// sempre; se a caneta ficou parada no fim e o traço parece uma forma, uma SEGUNDA operação
// ("Forma Automática") volta os pixels de antes do traço e desenha a forma com o mesmo pincel. Um
// Ctrl+Z devolve o traço livre; outro o apaga. No coop a forma vai como tiles (como o balde).
class CanvasAutoShapeHandler {
public:
    using OldTiles = std::unordered_map<uint64_t, TilePtr>;

    // Guarda um ponto do traço em andamento (só com a forma automática ligada).
    static void RecordPoint(CanvasWidget& w, const StrokePoint& point, bool first);
    // Tiles de antes do traço, copiados ANTES do commit (o commit limpa os do motor).
    [[nodiscard]] static OldTiles CaptureFreehandOldTiles(const CanvasWidget& w);
    // Depois do commit do traço. `release_ms` = timestamp do evento de soltar. true = trocou.
    static bool TryApply(CanvasWidget& w, double release_ms, const OldTiles& freehand_old);

private:
    static void RestartHint(CanvasWidget& w, Vec2 anchor);
    static void OnHintTimer(CanvasWidget& w);
    static void HideHint(CanvasWidget& w);
};

} // namespace Draw
