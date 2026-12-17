#pragma once

// Fluxo confiável do Draw Coop (F35): o que precisa sobreviver a uma queda de conexão.
// C++ puro, sem Qt. Cada lado numera na ordem de envio os quadros confiáveis que manda (1, 2, 3...),
// guarda os que o outro ainda não confirmou (Ack) e, na volta, reenvia do ponto exato em que o outro
// parou. Nada é aplicado duas vezes nem fora de ordem: um traço cortado no meio continua do ponto
// seguinte, com os mesmos pontos e tempos (I8).

#include "coop_protocol.hpp"

#include <deque>
#include <memory>
#include <utility>

namespace Draw::Coop {

// Quadros que entram no fluxo confiável, em cada sentido. O resto é efêmero (cursor, ping, prévia do
// traço dos outros, presença, checksum): perder um não muda o documento.
[[nodiscard]] bool IsReliableFromGuest(MsgType type) noexcept;
[[nodiscard]] bool IsReliableFromHost(MsgType type) noexcept;

// Quadros que passam à frente da fila de envio da conexão (CoopConnection): pequenos, efêmeros e
// sem ordem com o documento. Do Host: cursor, ping/pong e a prévia do traço dos outros. Do
// convidado: cursor e ping/pong — os pontos do traço dele são do fluxo confiável e ficam em ordem.
// O checksum de camada NÃO entra: ele só vale depois dos commits enviados antes dele.
[[nodiscard]] bool IsUrgentFromHost(MsgType type) noexcept;
[[nodiscard]] bool IsUrgentFromGuest(MsgType type) noexcept;

// Quadro já codificado, dividido entre a fila de reenvio e os sockets (um buffer para todos).
using SharedFrame = std::shared_ptr<const Bytes>;

// Fila de saída de um fluxo confiável. Conta todo quadro enviado e guarda os ainda não confirmados.
// Passando do teto, larga o que guardava: a conexão viva segue normal, mas quem cair antes de
// confirmar esses quadros não consegue mais retomar deste ponto (CanResendAfter devolve false).
class ReliableOutbox {
public:
    ReliableOutbox() noexcept = default;
    explicit ReliableOutbox(ResendLimits limits) noexcept : limits_(limits) {}

    // Registra um quadro enviado (ou a enviar). false = estourou o teto e a fila foi largada.
    bool Push(SharedFrame frame);
    // O outro lado recebeu os `count` primeiros quadros. false = número fora da faixa (menor que o
    // já confirmado ou maior que o enviado): quem manda isso viola o protocolo.
    [[nodiscard]] bool Acknowledge(uint64_t count) noexcept;
    // Dá para reenviar tudo depois dos `count` primeiros?
    [[nodiscard]] bool CanResendAfter(uint64_t count) const noexcept;
    // Chama `fn(const SharedFrame&)` para cada quadro depois dos `count` primeiros, em ordem.
    template <typename Fn>
    void ForEachAfter(uint64_t count, Fn&& fn) const {
        if (!CanResendAfter(count)) {
            return;
        }
        for (size_t i = static_cast<size_t>(count - base_); i < frames_.size(); ++i) {
            fn(frames_[i]);
        }
    }
    // Troca quadros guardados: `fn(const SharedFrame&)` devolve o quadro a guardar no lugar (o
    // próprio = fica). A contagem não muda: um quadro troca por um quadro.
    template <typename Fn>
    void Rewrite(Fn&& fn) {
        for (SharedFrame& frame : frames_) {
            SharedFrame next = fn(std::as_const(frame));
            bytes_ += next->size();
            bytes_ -= frame->size();
            frame = std::move(next);
        }
    }
    // Fluxo novo, do zero (o documento inteiro foi reenviado).
    void Reset() noexcept;
    // Larga o que está guardado sem mexer na contagem (o que o estouro do teto faz).
    void DropStored() noexcept;

    [[nodiscard]] uint64_t SentCount() const noexcept { return base_ + frames_.size(); }
    [[nodiscard]] uint64_t AckedCount() const noexcept { return acked_; }
    [[nodiscard]] size_t PendingFrames() const noexcept { return frames_.size(); }
    [[nodiscard]] size_t PendingBytes() const noexcept { return bytes_; }

private:
    ResendLimits limits_;
    std::deque<SharedFrame> frames_;   // frames_[i] é o quadro número base_ + i + 1
    uint64_t base_ = 0;                // quadros antes de frames_.front() (já fora da fila)
    uint64_t acked_ = 0;
    size_t bytes_ = 0;
};

} // namespace Draw::Coop
