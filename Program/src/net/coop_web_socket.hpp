#pragma once

#include <QByteArray>
#include <QObject>
#include <QSslSocket>
#include <QString>
#include <QTimer>
#include <QUrl>

namespace Draw::Coop {

// Cliente WebSocket (RFC 6455) do servidor de salas. Existe porque o QWebSocket entrega tudo o que
// chega na hora: não há como fazer quem manda esperar, nem mexer nas opções do socket, e a conexão
// do coop precisa das duas coisas.
//
// Mensagem de texto sai inteira em TextReceived. Mensagem binária é só um fio de bytes: vai para
// Read(), e a divisão em mensagens se perde.
class WebSocketLink final : public QObject {
    Q_OBJECT

public:
    // `url`: ws:// ou wss://, com o caminho.
    explicit WebSocketLink(QUrl url, QObject* parent = nullptr);

    void Open();
    [[nodiscard]] bool IsOpen() const noexcept { return stage_ == Stage::Open; }

    void SendText(const QByteArray& text);
    void SendBinary(const char* data, qint64 size);
    [[nodiscard]] qint64 BytesToWrite() const;

    [[nodiscard]] QByteArray Read(qint64 max_bytes);
    [[nodiscard]] qint64 BytesAvailable() const noexcept { return incoming_.size(); }
    void SetReadBufferBytes(qint64 bytes);   // 0 = sem teto

    // Entrega o que falta, se despede e fecha.
    void Finish();
    // A outra ponta já se despediu: fecha sem esperar por ela. O que chegou antes continua em Read(), e o
    // ReadyRead dele sai antes do Closed.
    void HangUp();
    void Abort();

    // Por que acabou. O código HTTP só vale se o servidor recusou antes de abrir (senão 0).
    [[nodiscard]] int HttpStatus() const noexcept { return http_status_; }
    [[nodiscard]] QString ErrorText() const { return error_; }

signals:
    void Opened();
    void TextReceived(const QByteArray& text);
    void ReadyRead();
    void Written();
    void Closed();   // uma vez só, depois de tudo o que chegou antes

private:
    enum class Stage { Idle, Connecting, Handshake, Open, Closing, Closed };
    enum class Opcode : quint8 { Continuation = 0x0, Text = 0x1, Binary = 0x2, Close = 0x8, Ping = 0x9, Pong = 0xA };

    void SendHandshake();
    // false = a resposta ainda não chegou inteira, ou a conexão foi recusada.
    [[nodiscard]] bool ReadHandshake();
    void Pump();
    void PumpFrames();
    // Cabeçalho do próximo quadro. false = falta chegar, ou é inválido (e a conexão já caiu).
    [[nodiscard]] bool ReadHeader();
    [[nodiscard]] bool ReadControl();
    [[nodiscard]] bool ReadContent(bool& got_data);
    void SendFrame(Opcode opcode, const char* data, qint64 size);
    void SchedulePump();
    void OnSocketEnded();
    void Fail(const QString& error);
    void End();
    void SendClose();

    QUrl url_;
    QSslSocket socket_;
    QTimer open_timer_;
    QByteArray key_;
    QByteArray incoming_;
    QByteArray text_;
    qint64 read_limit_ = 0;
    qint64 payload_left_ = 0;
    Opcode frame_ = Opcode::Binary;      // o quadro que está sendo lido
    Opcode message_ = Opcode::Binary;    // a mensagem a que ele pertence (Text ou Binary)
    bool frame_is_last_ = true;
    bool in_frame_ = false;
    bool in_message_ = false;
    bool pump_scheduled_ = false;
    bool socket_ended_ = false;
    bool hung_up_ = false;               // HangUp: nada depois disso é lido
    Stage stage_ = Stage::Idle;
    int http_status_ = 0;
    QString error_;
};

} // namespace Draw::Coop
