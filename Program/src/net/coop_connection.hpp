#pragma once

#include "coop_protocol.hpp"
#include "coop_reliable.hpp"
#include "coop_secure_channel.hpp"
#include "coop_transport.hpp"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <deque>
#include <functional>
#include <memory>

namespace Draw::Coop {

// Um transporte (TCP hoje) + decodificador de quadros. Usado pelo Host (um por cliente) e pelo Cliente.
//
// Contrato de vida: os handlers NAO podem destruir esta conexao de forma sincrona (o laco de
// leitura ainda esta na pilha). Quem quer descartar chama Close() e apaga depois, adiado; ou
// entrega a conexao a RetireConnection(), que espera a fila de saida esvaziar. Depois de Close(),
// nenhum quadro e entregue.
//
// Envio em duas pistas. Os quadros comuns saem em ordem, mas só um pouco de cada vez vai para o
// socket: o resto espera aqui. Os quadros urgentes (ver SetUrgentPolicy) são escritos na hora e
// passam à frente do que ainda espera — o cursor e o ping não ficam atrás de megabytes de
// ladrilhos numa conexão lenta. Quadro comum grande sai em pedaços (MsgType::Fragment), e um
// urgente pode passar entre dois pedaços; a outra ponta remonta antes de entregar.
class CoopConnection {
public:
    using FrameHandler = std::function<void(const Frame&)>;
    using ClosedHandler = std::function<void()>;
    using WrittenHandler = std::function<void()>;
    using UrgentPolicy = bool (*)(MsgType) noexcept;

    // Assume a posse do transporte.
    CoopConnection(CoopTransport* transport, FrameHandler on_frame, ClosedHandler on_closed);
    ~CoopConnection();

    CoopConnection(const CoopConnection&) = delete;
    CoopConnection& operator=(const CoopConnection&) = delete;

    void Send(MsgType type, const Bytes& payload = {});
    // Escreve um quadro JA codificado (broadcast: o mesmo buffer para todos os peers).
    void SendFrame(const SharedFrame& frame);
    // Quais tipos de quadro passam à frente da fila (IsUrgentFromHost / IsUrgentFromGuest). Sem
    // política, tudo sai em ordem.
    void SetUrgentPolicy(UrgentPolicy policy) noexcept { urgent_ = policy; }
    // Lê em fatias: depois de `slice_ms` tratando quadros, devolve a vez ao laço de eventos e segue
    // na volta. Nada se perde nem muda de ordem; quem manda mais do que se consegue tratar espera do
    // lado de lá (o transporte segura). Sem isto, uma rajada é tratada inteira de uma vez.
    void SetReadSlice(int slice_ms);
    // Um quadro que sozinho passa da fatia pode ficar pela metade: `finish` faz mais um pedaço e devolve
    // true quando acabou. O próximo quadro só é lido depois disso.
    void SetFinishHandler(std::function<bool()> finish) { finish_ = std::move(finish); }
    // Dali em diante tudo sai e entra cifrado; quadro que não abre derruba a conexão. Chamar com a fila
    // vazia, durante a entrada. `allow_plain_reject`: o anfitrião que não aceitou a prova ainda responde em
    // claro; vale até o primeiro quadro que abre.
    void Secure(const SecretBytes& send_key, const SecretBytes& receive_key, bool allow_plain_reject = false);
    [[nodiscard]] bool IsSecure() const noexcept { return channel_ != nullptr; }
    // A outra ponta devia provar a senha com um quadro cifrado e mandou outra coisa.
    [[nodiscard]] bool FailedToProve() const noexcept { return failed_to_prove_; }
    // Os quadros comuns de que nenhum byte saiu ainda, do mais antigo ao mais novo. `fn` devolve o
    // quadro que fica no lugar (o próprio = não mexe; nulo = tira da fila, só para quadro efêmero:
    // os do fluxo confiável são contados pelas duas pontas e só podem ser trocados).
    void RewriteWaiting(const std::function<SharedFrame(const SharedFrame&)>& fn);
    [[nodiscard]] bool HasWaiting() const noexcept { return !waiting_.empty(); }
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
    // O que ainda não saiu: o que espera aqui mais o que já está no socket.
    [[nodiscard]] qint64 BytesToWrite() const;

    [[nodiscard]] bool IsClosing() const noexcept { return closing_; }
    [[nodiscard]] bool IsClosed() const noexcept { return closed_notified_; }
    [[nodiscard]] QString FailureReason() const { return transport_ ? transport_->FailureReason() : QString(); }
    [[nodiscard]] qint64 MsSinceConnect() const { return since_connect_.elapsed(); }
    [[nodiscard]] qint64 MsSinceLastFrame() const { return last_frame_.elapsed(); }
    // Atividade = quadro recebido OU bytes nossos drenados pela outra ponta.
    [[nodiscard]] qint64 MsSinceLastActivity() const { return last_activity_.elapsed(); }

private:
    friend void RetireConnection(std::unique_ptr<CoopConnection> connection, int grace_ms);

    void OnReadyRead();
    // Trata os quadros que já chegaram. false = a fatia acabou e ainda há o que tratar.
    [[nodiscard]] bool ReadSlice();
    [[nodiscard]] bool FinishLastFrame();
    void OnTransportClosed();
    void Enqueue(SharedFrame frame);
    void WriteNow(const Bytes& frame);
    // Passa ao socket os quadros em espera, enquanto ele tiver pouco na fila (`all`: todos, ao fechar).
    void FeedSocket(bool all = false);
    // Pedaço recebido de um quadro grande. false = fluxo inválido (a conexão cai).
    [[nodiscard]] bool AcceptFragment(const Frame& fragment);
    // Entrega um quadro que chegou, aberto se o canal é cifrado. false = fluxo inválido.
    [[nodiscard]] bool Deliver(const Frame& frame);
    void DropCorrupted();
    void NotifyClosed();
    void OnGraceExpired();

    QPointer<CoopTransport> transport_;
    QPointer<QTimer> grace_timer_;
    FrameDecoder decoder_;
    FrameHandler on_frame_;
    ClosedHandler on_closed_;
    WrittenHandler on_written_;
    std::function<bool()> finish_;
    QElapsedTimer since_connect_;
    QElapsedTimer last_frame_;
    QElapsedTimer last_activity_;
    bool closing_ = false;
    bool closed_notified_ = false;
    size_t frames_encoded_ = 0;
    int read_slice_ms_ = 0;       // 0 = sem fatias
    bool reading_ = false;        // um handler pode girar o laço de eventos: não reentra
    QTimer read_timer_;           // a próxima fatia (membro: morre com a conexão)
    bool transport_closed_ = false;  // a outra ponta fechou; o que ela mandou antes ainda é tratado
    UrgentPolicy urgent_ = nullptr;
    std::unique_ptr<SecureChannel> channel_;   // nulo = ainda em claro
    bool peer_proved_ = false;                 // já abriu um quadro da outra ponta
    bool allow_plain_reject_ = false;
    bool failed_to_prove_ = false;
    std::deque<SharedFrame> waiting_;   // quadros comuns, em ordem, à espera de o socket esvaziar
    qint64 waiting_bytes_ = 0;
    size_t front_sent_ = 0;             // bytes de waiting_.front() que já saíram em pedaços
    Bytes incoming_;                    // quadro grande sendo remontado
};

// Assume a conexao, fecha com elegancia (a fila de saida — REJECT, BYE — termina de sair) e a
// destroi quando o socket fecha ou o prazo `grace_ms` vence. Os handlers do dono sao descartados:
// o dono pode ser destruido logo em seguida.
void RetireConnection(std::unique_ptr<CoopConnection> connection, int grace_ms = kCloseGraceMs);

// Conexoes aposentadas ainda vivas (diagnostico e testes).
[[nodiscard]] size_t RetiringConnectionCount() noexcept;

} // namespace Draw::Coop
