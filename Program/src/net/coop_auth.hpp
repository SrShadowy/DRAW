#pragma once

#include "coop_protocol.hpp"
#include <optional>
#include <string>
#include <string_view>

namespace Draw::Coop {

// Entrada na sala (ficha 16 §4): os dois lados provam que conhecem a senha sem mandá-la, com o CPace
// (CPACE-X25519-SHA512, draft-irtf-cfrg-cpace). Cada lado sorteia um segredo e manda uma parcela
// calculada com a senha; só quem usou a mesma senha chega à mesma chave. O que passa pela rede não
// serve para testar senhas depois: cada palpite custa uma conexão nova.

using SecretBytes = std::array<uint8_t, kSecretBytes>;

enum class PakeRole { Guest, Host };

// O que sai da troca. As chaves são de uma conexão só; quem volta depois de uma queda refaz a troca.
struct SessionKeys {
    SecretBytes guest_to_host{};
    SecretBytes host_to_guest{};
    AuthProof guest_proof{};   // o convidado manda; o anfitrião confere antes de confiar nele
    SessionKeys() = default;
    SessionKeys(const SessionKeys&) = default;
    SessionKeys& operator=(const SessionKeys&) = default;
    ~SessionKeys();   // apaga da memória
};

// Um lado da troca. Usar uma vez por conexão.
class PakeExchange {
public:
    PakeExchange(PakeRole role, const std::string& password, const Nonce& session_nonce);
    ~PakeExchange();
    PakeExchange(const PakeExchange&) = delete;
    PakeExchange& operator=(const PakeExchange&) = delete;

    [[nodiscard]] const PakeShare& Share() const noexcept { return share_; }
    // Vazio = parcela inválida (um ponto que daria uma chave conhecida): recusar a outra ponta.
    [[nodiscard]] std::optional<SessionKeys> Finish(const PakeShare& peer_share) const;

private:
    PakeRole role_;
    Nonce session_nonce_;
    SecretBytes scalar_{};
    PakeShare share_{};
};

// Os passos do CPace, à parte para conferir com os valores oficiais do padrão.
namespace Pake {
using SharedKey = std::array<uint8_t, 64>;
[[nodiscard]] PakeShare Generator(std::string_view password, std::string_view channel, std::string_view session);
[[nodiscard]] std::optional<PakeShare> ScalarMult(const SecretBytes& scalar, const PakeShare& point);
[[nodiscard]] SharedKey DeriveSharedKey(std::string_view session, const PakeShare& secret_point,
                                        const PakeShare& guest_share, std::string_view guest_data,
                                        const PakeShare& host_share, std::string_view host_data);
} // namespace Pake

// Nonce de fonte criptografica do sistema (QRandomGenerator::system()).
[[nodiscard]] Nonce RandomNonce();

// Comparacao em tempo constante (nao vaza por tempo quantos bytes bateram).
[[nodiscard]] bool ProofEquals(const AuthProof& a, const AuthProof& b) noexcept;

} // namespace Draw::Coop
