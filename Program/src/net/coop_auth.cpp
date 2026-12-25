#include "coop_auth.hpp"

#include <QRandomGenerator>
#include <algorithm>
#include <monocypher-ed25519.h>
#include <monocypher.h>

namespace Draw::Coop {

namespace {

constexpr std::string_view kGeneratorDomain = "CPace255";
constexpr std::string_view kSharedKeyDomain = "CPace255_ISK";
constexpr std::string_view kChannel = "DRAW-COOP";
constexpr std::string_view kKeysInfo = "DRAW-COOP session keys";
constexpr size_t kSha512BlockBytes = 128;
constexpr size_t kSha512Bytes = 64;

// Número como o CPace o escreve antes de cada texto: LEB128, 7 bits por byte.
constexpr uint8_t kLebMask = 0x7F;
constexpr uint8_t kLebMore = 0x80;
constexpr int kLebBits = 7;

// Curve25519: p = 2^255 - 19, em bytes do menos para o mais significativo.
constexpr uint8_t kPrimeLowByte = 0xED;
constexpr uint8_t kPrimeMidByte = 0xFF;
constexpr uint8_t kPrimeTopByte = 0x7F;
constexpr uint8_t kFieldTopMask = 0x7F;    // o número tem 255 bits
constexpr int kHalfFieldShift = 6;         // bit 254: a metade de cima do corpo

template <size_t N>
std::string_view View(const std::array<uint8_t, N>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

const uint8_t* Raw(std::string_view text) {
    return reinterpret_cast<const uint8_t*>(text.data());
}

template <size_t N>
std::array<uint8_t, N> RandomBytes() {
    std::array<uint8_t, N> bytes{};
    QRandomGenerator* rng = QRandomGenerator::system();
    for (uint8_t& b : bytes) {
        b = static_cast<uint8_t>(rng->generate());
    }
    return bytes;
}

void AppendWithLength(std::string& out, std::string_view text) {
    size_t length = text.size();
    do {
        const auto low = static_cast<uint8_t>(length & kLebMask);
        length >>= kLebBits;
        out.push_back(static_cast<char>(length > 0 ? (low | kLebMore) : low));
    } while (length > 0);
    out.append(text);
}

void Wipe(std::string& text) {
    crypto_wipe(text.data(), text.size());
}

// A Monocypher lê só 254 bits do ponto de partida; o CPace usa 255. Como o mapa depende só do
// quadrado, `r` e `p - r` dão o mesmo ponto: na metade de cima usa-se `p - r`. Sem desvio que
// dependa do valor, que vem da senha.
void FoldToLowerHalf(PakeShare& r) {
    r.back() &= kFieldTopMask;
    const auto upper = static_cast<uint8_t>(-(r.back() >> kHalfFieldShift));   // 0x00 ou 0xFF
    int borrow = 0;
    for (size_t i = 0; i < r.size(); ++i) {
        const int prime = (i == 0) ? kPrimeLowByte : (i + 1 == r.size()) ? kPrimeTopByte : kPrimeMidByte;
        const int diff = prime - r[i] - borrow;
        borrow = (diff >> 8) & 1;
        r[i] = static_cast<uint8_t>((diff & upper) | (r[i] & ~upper));
    }
}

} // namespace

SessionKeys::~SessionKeys() {
    crypto_wipe(guest_to_host.data(), guest_to_host.size());
    crypto_wipe(host_to_guest.data(), host_to_guest.size());
    crypto_wipe(guest_proof.data(), guest_proof.size());
}

namespace Pake {

PakeShare Generator(std::string_view password, std::string_view channel, std::string_view session) {
    std::string text;
    AppendWithLength(text, kGeneratorDomain);
    AppendWithLength(text, password);
    // Zeros até fechar o primeiro bloco do hash, contando o byte de tamanho deles.
    const size_t used = text.size() + 1;
    AppendWithLength(text, std::string(used < kSha512BlockBytes ? kSha512BlockBytes - used : 0, '\0'));
    AppendWithLength(text, channel);
    AppendWithLength(text, session);

    std::array<uint8_t, kSha512Bytes> hash{};
    crypto_sha512(hash.data(), Raw(text), text.size());
    PakeShare point{};
    std::copy_n(hash.begin(), point.size(), point.begin());
    FoldToLowerHalf(point);
    PakeShare generator{};
    crypto_elligator_map(generator.data(), point.data());
    Wipe(text);
    crypto_wipe(hash.data(), hash.size());
    crypto_wipe(point.data(), point.size());
    return generator;
}

std::optional<PakeShare> ScalarMult(const SecretBytes& scalar, const PakeShare& point) {
    PakeShare result{};
    crypto_x25519(result.data(), scalar.data(), point.data());
    const PakeShare neutral{};
    if (crypto_verify32(result.data(), neutral.data()) == 0) {
        return std::nullopt;   // ponto de ordem pequena: a chave seria conhecida de qualquer um
    }
    return result;
}

SharedKey DeriveSharedKey(std::string_view session, const PakeShare& secret_point, const PakeShare& guest_share,
                          std::string_view guest_data, const PakeShare& host_share, std::string_view host_data) {
    std::string text;
    AppendWithLength(text, kSharedKeyDomain);
    AppendWithLength(text, session);
    AppendWithLength(text, View(secret_point));
    AppendWithLength(text, View(guest_share));
    AppendWithLength(text, guest_data);
    AppendWithLength(text, View(host_share));
    AppendWithLength(text, host_data);
    SharedKey key{};
    crypto_sha512(key.data(), Raw(text), text.size());
    Wipe(text);
    return key;
}

} // namespace Pake

PakeExchange::PakeExchange(PakeRole role, const std::string& password, const Nonce& session_nonce)
    : role_(role), session_nonce_(session_nonce), scalar_(RandomBytes<kSecretBytes>()) {
    PakeShare generator = Pake::Generator(password, kChannel, View(session_nonce_));
    crypto_x25519(share_.data(), scalar_.data(), generator.data());
    crypto_wipe(generator.data(), generator.size());
}

PakeExchange::~PakeExchange() {
    crypto_wipe(scalar_.data(), scalar_.size());
}

std::optional<SessionKeys> PakeExchange::Finish(const PakeShare& peer_share) const {
    auto secret_point = Pake::ScalarMult(scalar_, peer_share);
    if (!secret_point) {
        return std::nullopt;
    }
    const bool guest = (role_ == PakeRole::Guest);
    Pake::SharedKey shared = Pake::DeriveSharedKey(View(session_nonce_), *secret_point,
                                                   guest ? share_ : peer_share, {}, guest ? peer_share : share_, {});
    SessionKeys keys;
    std::array<uint8_t, 2 * kSecretBytes + kAuthProofBytes> material{};
    crypto_sha512_hkdf_expand(material.data(), material.size(), shared.data(), shared.size(),
                              Raw(kKeysInfo), kKeysInfo.size());
    auto next = material.begin();
    std::copy_n(next, kSecretBytes, keys.guest_to_host.begin());
    next += kSecretBytes;
    std::copy_n(next, kSecretBytes, keys.host_to_guest.begin());
    next += kSecretBytes;
    std::copy_n(next, kAuthProofBytes, keys.guest_proof.begin());
    crypto_wipe(secret_point->data(), secret_point->size());
    crypto_wipe(shared.data(), shared.size());
    crypto_wipe(material.data(), material.size());
    return keys;
}

Nonce RandomNonce() {
    return RandomBytes<kNonceBytes>();
}

bool ProofEquals(const AuthProof& a, const AuthProof& b) noexcept {
    return crypto_verify32(a.data(), b.data()) == 0;
}

} // namespace Draw::Coop
