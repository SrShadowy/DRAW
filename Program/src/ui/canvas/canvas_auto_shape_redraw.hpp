#pragma once

#include "../../brush/stroke_auto_shape.hpp"
#include "../../core/tiles/tile.hpp"
#include <QObject>
#include <QTimer>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

class QEvent;
class QSinglePointEvent;

namespace Draw {

class Canvas;
class CanvasWidget;

// O redesenho da forma automática: troca o traço à mão, que já está no histórico, pela forma pintada
// com o mesmo pincel, e fecha como o passo "Forma Automática".
//
// É um traço inteiro. Com pincel leve ele termina dentro do próprio soltar. Com pincel pesado seriam
// segundos com a janela parada: passou de kStrokeQueueBudgetMs, o resto é pintado em fatias, com a
// janela atendida entre elas (a mesma opção das Preferências que liga a fila do traço pesado). A menor
// fatia é um carimbo. Os pontos e a ordem são os mesmos, então os pixels também.
//
// Enquanto falta pintar, dá para olhar em volta (roda, mover a vista, teclas que só se seguram).
// Qualquer outra entrada termina o redesenho antes de ser atendida, como na fila: ninguém age sobre
// uma forma pela metade. Em sala do Draw Coop não há fatias. O motor é um só, então há no máximo um
// redesenho por vez.
class CanvasAutoShapeRedraw : public QObject {
public:
    using OldTiles = std::unordered_map<uint64_t, TilePtr>;

    struct Plan {
        AutoShape shape;
        double pressure = 1;
        double start_ms = 0;   // relógio do primeiro ponto do traço à mão
        int layer_id = -1;
        bool on_mask = false;
    };

    // Volta os ladrilhos de antes do traço (`freehand_old`) e começa a pintar a forma.
    static void Start(CanvasWidget& widget, Plan plan, const OldTiles& freehand_old);
    // Ainda há forma sendo pintada em `widget`: a caneta já soltou, mas o motor segue num traço.
    [[nodiscard]] static bool Active(const CanvasWidget& widget) noexcept;
    // Pinta agora tudo o que falta, no canvas em que estiver.
    static void FinishNow();
    // O mesmo, só se a forma é desenhada em `canvas`.
    static void FinishOn(const Canvas& canvas);
    // `widget` está sendo destruído: larga a forma sem pintar mais nada. Fechar a janela já a terminou.
    static void Abandon(const CanvasWidget& widget) noexcept;
    // `event` vai ser entregue a `target`: termina antes, se ele não puder esperar. Quem segura
    // eventos e pode começar um redesenho ao soltá-los (a fila, o pouso) chama também.
    static void SettleBefore(const QObject* target, const QEvent& event);

    ~CanvasAutoShapeRedraw() override;

protected:
    bool eventFilter(QObject* target, QEvent* event) override;

private:
    CanvasAutoShapeRedraw(CanvasWidget& widget, Plan plan);
    void RestoreFreehand(const OldTiles& freehand_old);
    // Pinta por `budget_ms` (negativo = tudo). true = a forma está inteira.
    bool Paint(double budget_ms);
    void PaintNextPoint();
    void ShowPainted();
    void ContinueLater();
    void Complete();
    // `event` só olha em volta: não muda o documento nem o pincel.
    [[nodiscard]] bool LooksAround(const QObject* target, const QEvent& event) const;
    [[nodiscard]] bool MovesTheView(const QSinglePointEvent& press) const;

    CanvasWidget& widget_;
    Plan plan_;
    OldTiles shape_old_;        // o "antes" do passo de desfazer
    size_t next_point_ = 0;
    double clock_ms_ = 0;       // relógio dos pontos da forma
    int prev_stabilizer_ = 0;
    bool sliced_ = false;
    QTimer pump_;
};

} // namespace Draw
