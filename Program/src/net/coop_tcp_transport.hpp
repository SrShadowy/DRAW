#pragma once

#include "coop_transport.hpp"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

namespace Draw::Coop {

// Opções de socket que o coop precisa em qualquer transporte. Só valem com o descritor ativo.
void ApplyCoopSocketOptions(QAbstractSocket& socket);

class TcpTransport final : public CoopTransport {
public:
    TcpTransport(QString host, uint16_t port);
    // Assume a posse do socket, conectado ou não.
    explicit TcpTransport(QTcpSocket* socket);

    void Open() override;
    [[nodiscard]] bool IsOpen() const override;
    void Write(const char* data, qint64 size) override;
    [[nodiscard]] qint64 BytesToWrite() const override;
    [[nodiscard]] QByteArray Read(qint64 max_bytes) override;
    [[nodiscard]] qint64 BytesAvailable() const override;
    void SetReadBufferBytes(qint64 bytes) override;
    void Finish() override;
    void Abort() override;
    [[nodiscard]] QString PeerKey() const override;   // o IP

private:
    void EndSending();   // com a fila já entregue ao sistema: avisa que daqui não sai mais nada

    QTcpSocket* socket_;   // filho deste objeto
    bool finishing_ = false;
    QString host_;
    uint16_t port_ = 0;
};

class TcpListener final : public CoopListener {
    Q_OBJECT

public:
    TcpListener(QHostAddress address, uint16_t port);

    [[nodiscard]] bool Listen(QString& error) override;
    [[nodiscard]] bool IsListening() const override;
    void Close() override;
    [[nodiscard]] CoopTransport* TakePending() override;
    // A porta aberta de fato (com `port` 0, a que o sistema escolheu).
    [[nodiscard]] uint16_t Port() const;

private:
    QTcpServer server_;
    QHostAddress address_;
    uint16_t port_;
};

} // namespace Draw::Coop
