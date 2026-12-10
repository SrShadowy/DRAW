#include "coop_auth.hpp"

#include <QByteArray>
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <algorithm>
#include <cstring>

namespace Draw::Coop {

namespace {

// Separador de dominio do handshake: garante isolamento de protocolo e reforca a derivacao.
constexpr char kAuthDomain[] = "DRAW-COOP-AUTH-v1:";
constexpr int kPbkdf2Iterations = 20000;

QByteArray BuildSalt(const Nonce& host_nonce) {
    QByteArray salt(kAuthDomain);
    salt.append(reinterpret_cast<const char*>(host_nonce.data()),
                static_cast<qsizetype>(host_nonce.size()));
    return salt;
}

QByteArray BuildSecret(const std::string& password) {
    QByteArray secret(kAuthDomain);
    secret.append(password.data(), static_cast<qsizetype>(password.size()));
    return secret;
}

} // namespace

AuthProof ComputeAuthProof(const std::string& password,
                           const Nonce& host_nonce,
                           const Nonce& client_nonce) {
    const QByteArray derived = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256,
        BuildSecret(password),
        BuildSalt(host_nonce),
        kPbkdf2Iterations,
        static_cast<quint64>(kAuthProofBytes));

    QMessageAuthenticationCode mac(QCryptographicHash::Sha256, derived);
    mac.addData(QByteArrayView(kAuthDomain));
    mac.addData(QByteArrayView(reinterpret_cast<const char*>(host_nonce.data()),
                               static_cast<qsizetype>(host_nonce.size())));
    mac.addData(QByteArrayView(reinterpret_cast<const char*>(client_nonce.data()),
                               static_cast<qsizetype>(client_nonce.size())));
    const QByteArray digest = mac.result();
    AuthProof proof{};
    const size_t copy_bytes = std::min(proof.size(), static_cast<size_t>(digest.size()));
    std::memcpy(proof.data(), digest.constData(), copy_bytes);
    return proof;
}

Nonce RandomNonce() {
    Nonce nonce{};
    QRandomGenerator* rng = QRandomGenerator::system();
    for (uint8_t& b : nonce) {
        b = static_cast<uint8_t>(rng->generate());
    }
    return nonce;
}

bool ProofEquals(const AuthProof& a, const AuthProof& b) noexcept {
    uint8_t diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

} // namespace Draw::Coop
