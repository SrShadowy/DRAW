#include "coop_secure_channel.hpp"

#include <algorithm>
#include <monocypher.h>

namespace Draw::Coop {

namespace {
constexpr size_t kMacBytes = 16;
constexpr size_t kTypeBytes = 2;
constexpr size_t kTypeOffset = 6;       // no cabeçalho do quadro: depois do magic e da versão
constexpr size_t kStreamNonceBytes = 24;
constexpr int kByteBits = 8;
} // namespace

struct SecureChannel::State {
    crypto_aead_ctx send{};
    crypto_aead_ctx receive{};
};

SecureChannel::SecureChannel(const SecretBytes& send_key, const SecretBytes& receive_key)
    : state_(std::make_unique<State>()) {
    // Nonce fixo: cada chave nasce de uma troca nova e vale para uma conexão e um sentido só.
    const std::array<uint8_t, kStreamNonceBytes> nonce{};
    crypto_aead_init_x(&state_->send, send_key.data(), nonce.data());
    crypto_aead_init_x(&state_->receive, receive_key.data(), nonce.data());
}

SecureChannel::~SecureChannel() {
    crypto_wipe(state_.get(), sizeof(State));
}

Bytes SecureChannel::Seal(const Bytes& frame) {
    const size_t body = frame.size() - kFrameHeaderBytes;
    Bytes sealed(kTypeBytes + body + kMacBytes);
    const auto type = frame.begin() + kTypeOffset;
    std::copy(type, type + kTypeBytes, sealed.begin());
    std::copy(frame.begin() + kFrameHeaderBytes, frame.end(), sealed.begin() + kTypeBytes);
    const size_t text = kTypeBytes + body;
    crypto_aead_write(&state_->send, sealed.data(), sealed.data() + text, nullptr, 0, sealed.data(), text);
    return EncodeFrame(MsgType::Sealed, sealed);
}

std::optional<Frame> SecureChannel::Open(const Frame& sealed) {
    if (sealed.type != MsgType::Sealed || sealed.payload.size() < kTypeBytes + kMacBytes) {
        return std::nullopt;
    }
    const size_t text = sealed.payload.size() - kMacBytes;
    Bytes plain(text);
    if (crypto_aead_read(&state_->receive, plain.data(), sealed.payload.data() + text, nullptr, 0,
                         sealed.payload.data(), text) != 0) {
        return std::nullopt;
    }
    Frame frame;
    frame.type = static_cast<MsgType>(plain[0] | (plain[1] << kByteBits));
    frame.payload.assign(plain.begin() + kTypeBytes, plain.end());
    return frame;
}

} // namespace Draw::Coop
