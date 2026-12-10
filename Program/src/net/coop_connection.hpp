#pragma once

#include "coop_protocol.hpp"

#include <QElapsedTimer>
#include <QPointer>
#include <QString>
#include <QTcpSocket>
#include <QTimer>
#include <functional>
#include <memory>

namespace Draw::Coop {

// Um socket TCP + decodificador de quadros. Usado pelo Host (um por cliente) e pelo Cliente.
//
// Contrato de vida: os handlers NAO podem destruir esta conexao de forma sincrona (o laco de
// leitura ainda esta na pilha). Quem quer descartar chama Close() e apaga depois, adiado; ou
// entrega a conexao a RetireConnection(), que espera a fila de saida esvaziar. Depois de Close(),
// nenhum quadro e entregue.
class CoopConnection {
public:
    using FrameHandler = std::function<void(const Frame&)>;
    using ClosedHandler = std::function<void()>;
    using WrittenHandler = std::function<void()>;

    // Assume a posse do socket.
    CoopConnection(QTcpSocket* socket, FrameHandler on_frame, ClosedHandler on_closed);
    ~CoopConnection();

    CoopConnection(const CoopConnection&) = delete;
    CoopConnection& operator=(const CoopConnection&) = delete;

    void Send(MsgType type, const Bytes& payload = {});
    // Escreve um quadro JA codificado (broadcast: o mesmo buffer para todos os peers).
    void SendFrame(const Bytes& frame);
    // Diagnostico e testes: quantos quadros esta conexao codificou (EncodeFrame).
    [[nodiscard]] size_t FramesEncoded() const noexcept { return frames_encoded_; }
    // Envia o que ja esta na fila e encerra. Se a fila nao esvaziar em `grace_ms` (a outra ponta
    // parou de ler), forca abort() e notifica o fechamento: nunca fica meio-aberta. Idempotente.
    void Close(int grace_ms = kCloseGraceMs);
    // Corta já, sem esvaziar a fila de saída nem avisar a outra ponta: o que uma queda de rede faz.
    // Notifica o fechamento na hora (o handler não pode destruir esta conexão de forma síncrona).
    void Abort();

    // Chamado quando bytes saem da fila (contrapressao do envio do snapshot).
    void SetWrittenHandler(WrittenHandler on_written) { on_written_ = std::move(on_written); }
    [[nodiscard]] qint64 BytesToWrite() const;

    [[nodiscard]] bool IsClosing() const noexcept { return closing_; }
    [[nodiscard]] bool IsClosed() const noexcept { return closed_notified_; }
    [[nodiscard]] qint64 MsSinceConnect() const { return since_connect_.elapsed(); }
    [[nodiscard]] qint64 MsSinceLastFrame() const { return last_frame_.elapsed(); }
    // Atividade = quadro recebido OU bytes nossos drenados pela outra ponta.
    [[nodiscard]] qint64 MsSinceLastActivity() const { return last_activity_.elapsed(); }
    [[nodiscard]] QString PeerAddress() const;

private:
    friend void RetireConnection(std::unique_ptr<CoopConnection> connection, int grace_ms);

    void OnReadyRead();
    void NotifyClosed();
    void OnGraceExpired();

    QPointer<QTcpSocket> socket_;
    QPointer<QTimer> grace_timer_;
    FrameDecoder decoder_;
    FrameHandler on_frame_;
    ClosedHandler on_closed_;
    WrittenHandler on_written_;
    QElapsedTimer since_connect_;
    QElapsedTimer last_frame_;
    QElapsedTimer last_activity_;
    bool closing_ = false;
    bool closed_notified_ = false;
    size_t frames_encoded_ = 0;
};

// Assume a conexao, fecha com elegancia (a fila de saida — REJECT, BYE — termina de sair) e a
// destroi quando o socket fecha ou o prazo `grace_ms` vence. Os handlers do dono sao descartados:
// o dono pode ser destruido logo em seguida.
void RetireConnection(std::unique_ptr<CoopConnection> connection, int grace_ms = kCloseGraceMs);

// Conexoes aposentadas ainda vivas (diagnostico e testes).
[[nodiscard]] size_t RetiringConnectionCount() noexcept;

} // namespace Draw::Coop
