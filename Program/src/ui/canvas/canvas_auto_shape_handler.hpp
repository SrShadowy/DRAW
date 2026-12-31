#pragma once

#include "../../brush/stroke_auto_shape.hpp"
#include "../../brush/stroke_point.hpp"
#include "../../core/tiles/tile.hpp"
#include <QPainter>
#include <QTimer>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace Draw {

class CanvasWidget;
struct CanvasPointerEvent;

// Aviso no overlay enquanto a caneta está parada no fim do traço: na metade do tempo, "Identificando
// forma…"; no tempo todo, a forma reconhecida ("solte para aplicar") e a prévia dela; ao soltar, "Aplicado". O timer
// só MOSTRA o aviso: quem decide é o timestamp dos eventos (I8). Na mesa digitalizadora chegam eventos
// com a caneta parada; o timer só recomeça quando a caneta sai do raio de tremor.
struct AutoShapeHint {
    QTimer timer;
    Vec2 anchor{0, 0};
    int phase = 0;          // 0 = nada mostrado, 1 = identificando, 2 = forma (ou nenhuma) mostrada
    bool connected = false;
};

// F26b — a forma já apareceu e a caneta continua encostada: mover estica, soltar aplica.
struct AutoShapeHold {
    AutoShape recognized;
    AutoShape fitted;        // como está agora
    Vec2 grab{0, 0};         // onde a caneta estava quando ela apareceu
    bool moving = false;     // saiu do raio de tremor: os movimentos não entram mais no traço à mão
    bool dropped = false;    // Esc: fica o traço à mão
};

struct CanvasAutoShapeState {
    AutoShapeSettings settings;
    std::vector<StrokePoint> points;   // do traço em andamento
    std::optional<AutoShapeHold> hold;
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
    // Depois do commit do traço. `release_ms` = timestamp do evento de soltar. true = trocou (com
    // pincel pesado a forma ainda está sendo pintada: canvas_auto_shape_redraw.hpp).
    static bool TryApply(CanvasWidget& w, double release_ms, const OldTiles& freehand_old);

    // F26b: com a forma na tela, o movimento a estica. true = consumido (não vai para o traço).
    static bool HandleMove(CanvasWidget& w, const CanvasPointerEvent& ev);
    // Esc com a caneta encostada: desiste da forma. false = não havia forma na tela.
    static bool Drop(CanvasWidget& w);
    static void DrawOverlay(QPainter& painter, const CanvasWidget& w);
    // Avisos do redesenho (canvas_auto_shape_redraw.hpp): ainda pintando a forma, e pronta.
    static void NotifyDrawing(CanvasWidget& w, AutoShapeKind kind);
    static void NotifyApplied(CanvasWidget& w, AutoShapeKind kind);

private:
    static void RestartHint(CanvasWidget& w, Vec2 anchor);
    static void OnHintTimer(CanvasWidget& w);
    static void HideHint(CanvasWidget& w);
};

} // namespace Draw
