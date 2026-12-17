#pragma once

// Fio lento das sondas da sala (coop_slow_link_probe, coop_queue_probe): repasse TCP local que
// limita a banda e atrasa cada sentido, e conta os bytes que passaram.

#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <algorithm>
#include <cstdint>
#include <deque>
#include <utility>

namespace DrawTest {

inline constexpr int kLinkTickMs = 5;
inline constexpr int kLinkBitsPerByte = 8;
inline constexpr qint64 kLinkBufferBytes = 16 * 1024;   // o fio não guarda mais que isto por sentido

// Um sentido do fio: lê da origem só o que a banda permite e entrega ao destino depois do atraso.
struct Pipe {
    QTcpSocket* from = nullptr;
    QTcpSocket* to = nullptr;
    double budget = 0;
    qint64 passed = 0;   // bytes lidos da origem até aqui
    std::deque<std::pair<qint64, QByteArray>> in_flight;   // (quando entrega, bytes)

    void Tick(qint64 now_ms, double bytes_per_tick, int delay_ms) {
        if (!from || !to) {
            return;
        }
        budget = std::min(budget + bytes_per_tick, bytes_per_tick * 2);
        const qint64 take = std::min<qint64>(static_cast<qint64>(budget), from->bytesAvailable());
        if (take > 0) {
            in_flight.emplace_back(now_ms + delay_ms, from->read(take));
            budget -= static_cast<double>(take);
            passed += take;
        }
        while (!in_flight.empty() && in_flight.front().first <= now_ms) {
            to->write(in_flight.front().second);
            in_flight.pop_front();
        }
    }
};

// Repasse TCP local com banda e atraso. O convidado conecta aqui; daqui sai a conexão ao anfitrião.
class SlowLink : public QObject {
public:
    SlowLink(uint16_t host_port, int kbit, int delay_ms)
        : bytes_per_tick_(kbit * 1000.0 / kLinkBitsPerByte * kLinkTickMs / 1000.0), delay_ms_(delay_ms) {
        server_.listen(QHostAddress::LocalHost, 0);
        connect(&server_, &QTcpServer::newConnection, this, [this, host_port]() {
            QTcpSocket* guest_side = server_.nextPendingConnection();
            auto* host_side = new QTcpSocket(this);
            Shrink(guest_side);
            connect(host_side, &QTcpSocket::connected, this, [this, host_side]() { Shrink(host_side); });
            host_side->connectToHost(QHostAddress::LocalHost, host_port);
            to_host_ = Pipe{guest_side, host_side};
            to_guest_ = Pipe{host_side, guest_side};
        });
        clock_.start();
        connect(&timer_, &QTimer::timeout, this, [this]() {
            const qint64 now = clock_.elapsed();
            to_host_.Tick(now, bytes_per_tick_, delay_ms_);
            to_guest_.Tick(now, bytes_per_tick_, delay_ms_);
        });
        timer_.setTimerType(Qt::PreciseTimer);
        timer_.start(kLinkTickMs);
    }
    [[nodiscard]] uint16_t Port() const { return server_.serverPort(); }
    [[nodiscard]] qint64 BytesToGuest() const { return to_guest_.passed; }
    [[nodiscard]] qint64 BytesToHost() const { return to_host_.passed; }

private:
    // Fio de verdade não tem megabytes de espera: nem o Qt nem o sistema guardam além do pouco.
    static void Shrink(QTcpSocket* socket) {
        socket->setReadBufferSize(kLinkBufferBytes);
        socket->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, static_cast<int>(kLinkBufferBytes));
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    }

    QTcpServer server_;
    QTimer timer_;
    QElapsedTimer clock_;
    Pipe to_host_;
    Pipe to_guest_;
    double bytes_per_tick_;
    int delay_ms_;
};

} // namespace DrawTest
