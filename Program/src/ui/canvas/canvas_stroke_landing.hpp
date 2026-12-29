#pragma once

#include "../../core/base/types.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <cstddef>

namespace Draw {

class Canvas;
class CanvasWidget;

// O pouso do traço (F64, camada residente): soltar a caneta não espera os pixels voltarem da placa.
//
// Num traço gigante são centenas de MB; trazer, recompor e reenviar tudo dentro do evento de soltar
// parava a janela (medido no log de quem testa: 46 a 384 ms). Aqui o último carimbo é dado na hora, a
// tela segue mostrando a camada da placa e a volta acontece em passos curtos, com a janela livre.
// Quando tudo chegou, o traço fecha pelo caminho de sempre (CanvasPointerHandler::CompleteStroke):
// histórico, forma automática, miniaturas.
//
// Até lá o traço continua aberto no motor. Por isso o pouso termina na hora, esperando o que faltar,
// quando alguém aperta, digita, gira a roda, fecha a janela ou vai alterar o documento: quem age depois
// de soltar encontra o traço pronto. O acelerador é um só, então há no máximo um pouso por vez.
class CanvasStrokeLanding : public QObject {
public:
    // Começa o pouso do traço aberto em `widget`. false = não vale a pena (o traço não está residente
    // ou falta pouco para trazer) e nada foi feito: quem chama fecha o traço agora.
    [[nodiscard]] static bool Start(CanvasWidget& widget, Vec2 end_pos, double release_ms);
    // O traço de `widget` já acabou para a mão, mas ainda está pousando?
    [[nodiscard]] static bool Active(const CanvasWidget& widget) noexcept;
    // Termina agora o pouso em andamento, se houver, no canvas em que ele estiver.
    static void FinishNow();
    // O mesmo, só se o traço que está pousando é desenhado em `canvas`.
    static void FinishOn(const Canvas& canvas);

    ~CanvasStrokeLanding() override;

protected:
    bool eventFilter(QObject* target, QEvent* event) override;

private:
    CanvasStrokeLanding(CanvasWidget& widget, Vec2 end_pos, double release_ms);
    void Step();
    void Complete();

    CanvasWidget& widget_;
    Vec2 end_pos_;
    double release_ms_ = 0;
    QTimer timer_;
    QElapsedTimer clock_;
    double worst_step_ms_ = 0;
};

} // namespace Draw
