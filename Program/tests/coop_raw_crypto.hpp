#pragma once

// A entrada cifrada da sala (protocolo 15) para participantes "crus" dos testes: os que falam o
// protocolo à mão sobre um QTcpSocket, para mandar o que um cliente normal nunca mandaria.

#include "net/coop_auth.hpp"
#include "net/coop_secure_channel.hpp"

#include <cassert>
#include <memory>
#include <optional>
#include <string>

namespace DrawTest {

class RawCrypto {
public:
    explicit RawCrypto(const std::string& password)
        : nonce_(Draw::Coop::RandomNonce()),
          pake_(std::make_unique<Draw::Coop::PakeExchange>(Draw::Coop::PakeRole::Guest, password, nonce_)) {}

    [[nodiscard]] Draw::Coop::Bytes Hello(const std::string& app_version = Draw::Coop::kCoopAppVersion) const {
        return Encode(Draw::Coop::HelloMsg{app_version, nonce_, pake_->Share()});
    }
    // O conteúdo do Auth. Depois de mandá-lo, chamar Secure(): dali em diante tudo vai cifrado.
    [[nodiscard]] Draw::Coop::Bytes Auth(const Draw::Coop::Frame& challenge_frame) {
        const auto challenge = Draw::Coop::DecodeChallenge(challenge_frame.payload);
        assert(challenge);
        keys_ = pake_->Finish(challenge->share);
        assert(keys_);
        return Encode(Draw::Coop::AuthMsg{keys_->guest_proof});
    }
    void Secure() {
        channel_ = std::make_unique<Draw::Coop::SecureChannel>(keys_->guest_to_host, keys_->host_to_guest);
    }
    // Quadro pronto para o socket.
    [[nodiscard]] Draw::Coop::Bytes Pack(const Draw::Coop::Bytes& frame) {
        return channel_ ? channel_->Seal(frame) : frame;
    }
    // Abre o que chegou; o que veio em claro (antes da prova, ou a recusa da senha) passa como está.
    void Unpack(Draw::Coop::Frame& frame) {
        if (channel_ && frame.type == Draw::Coop::MsgType::Sealed) {
            auto opened = channel_->Open(frame);
            assert(opened);
            frame = std::move(*opened);
        }
    }

private:
    Draw::Coop::Nonce nonce_;
    std::unique_ptr<Draw::Coop::PakeExchange> pake_;
    std::optional<Draw::Coop::SessionKeys> keys_;
    std::unique_ptr<Draw::Coop::SecureChannel> channel_;
};

} // namespace DrawTest
