#pragma once

#include <QtGui/qtguiglobal.h>

#if QT_CONFIG(opengl)
#include <QOpenGLExtraFunctions>
#include <cstdint>
#include <deque>

namespace Draw::Gpu {

// Trabalho enviado entre duas marcas na fila da placa (um carimbo de 5000 px sozinho passa disto).
inline constexpr int64_t kWorkPixelsPerFence = int64_t{16} << 20;
// Blocos que a placa pode dever: um sendo feito e outro esperando, para ela nunca ficar parada.
inline constexpr std::size_t kMaxFencesInFlight = 2;

// Quanto trabalho o traço pode deixar acumulado na placa. Mandar um carimbo custa muito menos ao
// processador do que fazê-lo custa à placa; sem ler nada de volta (camada residente com a vista
// direto na janela) ninguém esperava por ela, e a fila crescia enquanto a caneta andasse. Fila longa
// é tela atrasada e, no Windows, risco de o sistema derrubar o driver que parece travado.
// Todas as chamadas são com o contexto do DRAW corrente, menos CloseBlock.
class WorkQueue {
public:
    // Mais `pixels` foram mandados desenhar. Com a fila cheia, espera o bloco mais antigo terminar.
    void Submit(QOpenGLExtraFunctions* gl, int64_t pixels);
    // O próximo Submit fecha o bloco, qualquer que seja o tamanho dele: a tela também foi desenhada.
    void CloseBlock() noexcept { pixels_ = kWorkPixelsPerFence; }
    // Fim do traço: esquece as marcas.
    void Clear(QOpenGLExtraFunctions* gl);
    [[nodiscard]] std::size_t InFlight() const noexcept { return fences_.size(); }

private:
    void WaitOldest(QOpenGLExtraFunctions* gl);

    std::deque<GLsync> fences_;
    int64_t pixels_ = 0;
    bool warned_ = false;   // uma linha de log por traço
};

} // namespace Draw::Gpu

#endif // QT_CONFIG(opengl)
