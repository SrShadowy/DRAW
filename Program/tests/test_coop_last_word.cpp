// Fechar a conexão com bytes por ler: o sistema a cortava, e quem ainda mandava dados levava o erro antes de
// ler a última mensagem. Numa sala, quem pintava quando o anfitrião a encerrou ficava um minuto tentando voltar.
#include "event_wait.hpp"
#include "net/coop_tcp_transport.hpp"

#include <QByteArray>
#include <QCoreApplication>
#include <QHostAddress>
#include <QSemaphore>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <cassert>
#include <iostream>
#include <memory>

using namespace Draw::Coop;

namespace {

constexpr int kWaitMs = 10000;
constexpr int kRounds = 10;
constexpr int kUnreadBytes = 100 * 1024;
constexpr int kStillSendingBytes = 64;
constexpr int kStillSendingTimes = 3;
constexpr int kSettleMs = 20;

// O convidado, sem laço de eventos: nada nele lê ou manda fora da hora que o teste escolhe.
struct Guest {
    uint16_t port = 0;
    QSemaphore sent;     // já mandou o que o anfitrião não vai ler
    QSemaphore ended;    // o anfitrião já fechou
    QByteArray heard;
    bool closed = false;

    void Run() {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, port);
        const bool connected = socket.waitForConnected(kWaitMs);
        assert(connected);
        (void)connected;
        socket.write(QByteArray(kUnreadBytes, 'p'));
        while (socket.bytesToWrite() > 0 && socket.waitForBytesWritten(kSettleMs)) {
        }
        sent.release();
        ended.acquire();
        for (int i = 0; i < kStillSendingTimes; ++i) {
            socket.write(QByteArray(kStillSendingBytes, 'p'));   // continua pintando, sem saber
            socket.flush();
        }
        while (socket.state() == QAbstractSocket::ConnectedState && socket.waitForReadyRead(kWaitMs)) {
            heard += socket.readAll();
        }
        heard += socket.readAll();
        closed = socket.state() == QAbstractSocket::UnconnectedState;
    }
};

// `last_words`: quanto a ponta que fecha ainda manda. Acima do buffer do sistema, sai aos poucos.
void TestLastWord(const char* name, int last_words) {
    std::cout << "  " << name << std::endl;
    for (int round = 0; round < kRounds; ++round) {
        QTcpServer server;
        const bool listening = server.listen(QHostAddress::LocalHost, 0);
        assert(listening);
        Guest guest;
        guest.port = server.serverPort();
        const std::unique_ptr<QThread> thread(QThread::create([&guest]() { guest.Run(); }));
        thread->start();
        const bool arrived = DrawTest::WaitFor([&]() { return server.hasPendingConnections(); }, kWaitMs);
        assert(arrived);
        TcpTransport host(server.nextPendingConnection());
        guest.sent.acquire();   // o laço parado: os bytes dele ficam por ler

        const QByteArray farewell(last_words, 'f');
        host.Write(farewell.constData(), farewell.size());
        host.Finish();
        DrawTest::PumpEventsFor(kSettleMs);
        guest.ended.release();
        // Só o convidado: no Wine quem fechou nem sempre fica sabendo que o outro também saiu, e para isso a
        // CoopConnection tem prazo.
        const bool finished = DrawTest::WaitFor([&]() { return thread->isFinished(); }, 2 * kWaitMs);
        assert(finished);
        assert(guest.closed && guest.heard == farewell);
        (void)listening;
        (void)arrived;
        (void)finished;
    }
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    TestLastWord("mensagem curta", 16);
    TestLastWord("fila maior que o buffer do sistema", 1024 * 1024);
    std::cout << "CoopLastWord: todos os testes passaram." << std::endl;
    return 0;
}
