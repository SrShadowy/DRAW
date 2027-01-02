// WebSocketLink: as formas de terminar a conexão. Separado de coop_web_socket.cpp (teto G5).

#include "coop_web_socket.hpp"

#include <QtEndian>
#include <array>

namespace Draw::Coop {

namespace {
constexpr quint16 kCloseNormal = 1000;
} // namespace

void WebSocketLink::OnSocketEnded() {
    socket_ended_ = true;
    Pump();   // o que chegou antes do fim ainda vale
}

void WebSocketLink::Fail(const QString& error) {
    if (stage_ == Stage::Closed) {
        return;
    }
    error_ = error;
    Abort();
}

void WebSocketLink::End() {
    if (stage_ == Stage::Closed) {
        return;
    }
    stage_ = Stage::Closed;
    open_timer_.stop();
    if (hung_up_) {
        socket_.disconnectFromHost();   // só agora: o aviso dele não pode passar na frente do ReadyRead
    }
    emit Closed();
}

void WebSocketLink::SendClose() {
    std::array<char, sizeof(quint16)> code{};
    qToBigEndian(kCloseNormal, code.data());
    SendFrame(Opcode::Close, code.data(), code.size());
}

void WebSocketLink::HangUp() {
    if (stage_ != Stage::Open && stage_ != Stage::Closing) {
        return Abort();
    }
    if (stage_ == Stage::Open) {
        SendClose();
    }
    stage_ = Stage::Closing;
    hung_up_ = true;
    socket_ended_ = true;
    SchedulePump();   // a leitura em andamento já avisa o fim; isto é para quem chama de fora dela
}

void WebSocketLink::Finish() {
    if (stage_ == Stage::Closing) return;
    if (stage_ != Stage::Open) return Abort();
    SendClose();
    stage_ = Stage::Closing;
    socket_.flush();
    SchedulePump();   // o que estava retido pelo teto de leitura não pode esconder a resposta
}

void WebSocketLink::Abort() {
    if (stage_ == Stage::Closed) {
        return;
    }
    stage_ = Stage::Closed;   // antes do abort: ele emite disconnected
    open_timer_.stop();
    socket_.abort();
    emit Closed();
}

} // namespace Draw::Coop
